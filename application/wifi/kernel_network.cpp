/* Native BSD Apple80211 control interface. Firmware commands are executed
 * exclusively by kernel_wifi's owner, never under a socket/ifnet callback.
 * IO80211Interface is our registry service, not Apple's binary C++ ABI. */
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSString.h>
extern "C" {
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/mbuf.h>
#include <sys/systm.h>
#include <sys/sockio.h>
#include <net/if.h>
#include <net/if_ether.h>
#include <net/if_types.h>
#include <net/if_dl.h>
#include <net/ethernet.h>
#include <net/kpi_interface.h>
#include <kern/clock.h>
#include <mach/vm_param.h>
#include <lk/xnu_wifi.h>
#include <lk/wifi_ios.h>
}
static_assert(sizeof(lk_wifi_ios_request)==40,"iOS16 ioctl size");
static_assert(__builtin_offsetof(lk_wifi_ios_request,data)==32,"iOS16 user pointer");
class IO80211Interface:public IOService {
    OSDeclareDefaultStructors(IO80211Interface);
};
OSDefineMetaClassAndStructors(IO80211Interface,IOService);
/* One physical adapter. Keep callback storage and its lock valid even after
 * asynchronous ifnet_detach; no callback retains the worker's stack probe. */
static struct {
    IOLock *lock;
    ifnet_t interface;
    IO80211Interface *service;
    lk_wifi_ios_state state;
    bool alive,pending,inflight;
    unsigned requested,generation,completed;
    int error;
    unsigned char mac[6];
    char name[16];
    unsigned logged;
    lk_wifi_network_status status;
} net;
static errno_t output(ifnet_t,mbuf_t packet)
{
    /* Never leak or DMA a packet before an associated data path exists. */
    mbuf_freem(packet);return ENETDOWN;
}
static void detached(ifnet_t interface){ifnet_release(interface);}
static int result(unsigned type,bool set,int error)
{
    IOLockLock(net.lock);
    if(set)++net.status.sets;else ++net.status.gets;
    net.status.last_type=type;net.status.last_error=error;
    IOLockUnlock(net.lock);return error;
}
static errno_t media(void *data,unsigned size)
{
    lk_u64 address;unsigned count;
    int error=lk_wifi_ios_media(data,size,&address,&count);
    if(!error && count){
        if(address>=MACH_VM_MAX_ADDRESS || count>MACH_VM_MAX_ADDRESS-address)error=EFAULT;
        else {const unsigned word=0x80;error=copyout(&word,(user_addr_t)address,count);}
    }
    if(net.lock){IOLockLock(net.lock);++net.status.media;IOLockUnlock(net.lock);}
    return error;
}
static errno_t ioctl(ifnet_t interface,unsigned long cmd,void *data)
{
    if(!data && cmd!=SIOCSIFFLAGS)return EINVAL;
    unsigned media_size=lk_wifi_ios_media_size(cmd);
    if(media_size)return media(data,media_size);
    if(cmd==SIOCSIFFLAGS)return 0;
    if(cmd==SIOCSIFMTU){unsigned mtu=((ifreq *)data)->ifr_mtu;
        return mtu>=576 && mtu<=1500 ? ifnet_set_mtu(interface,mtu):EINVAL;}
    if(cmd!=LK_WIFI_IOS_GET && cmd!=LK_WIFI_IOS_SET)return EOPNOTSUPP;
    lk_wifi_ios_request r;memcpy(&r,data,sizeof(r));
    if(strncmp(r.name,net.name,sizeof(r.name)) || !r.data || r.length>LK_WIFI_IOS_DATA_MAX ||
       r.data>=MACH_VM_MAX_ADDRESS || r.length>MACH_VM_MAX_ADDRESS-r.data)return result(r.type,cmd==LK_WIFI_IOS_SET,EINVAL);
    unsigned char buffer[LK_WIFI_IOS_DATA_MAX];unsigned used=0;
    IOLockLock(net.lock);
    if(!net.alive){IOLockUnlock(net.lock);return result(r.type,cmd==LK_WIFI_IOS_SET,ENXIO);}
    lk_wifi_ios_state state=net.state;
    bool log=net.logged<16;if(log)++net.logged;
    IOLockUnlock(net.lock);
    int error;
    if(cmd==LK_WIFI_IOS_GET){
        error=lk_wifi_ios_get(&state,r.type,buffer,r.length,&used);
        if(!error)error=copyout(buffer,(user_addr_t)r.data,used);
        if(!error){((lk_wifi_ios_request *)data)->length=used;}
    }else{
        if(r.type!=19)return result(r.type,true,EOPNOTSUPP);
        if(r.length!=24)return result(r.type,true,EINVAL);
        error=copyin((user_addr_t)r.data,buffer,r.length);
        unsigned enabled=0;if(!error)error=lk_wifi_ios_power(buffer,r.length,&enabled);
        if(error)return result(r.type,true,error);
        IOLockLock(net.lock);
        if(!net.alive)error=ENXIO;
        else if(net.pending || net.inflight)error=EBUSY;
        else if(net.state.enabled!=enabled){
            net.pending=true;net.requested=enabled;unsigned generation=++net.generation;
            uint64_t deadline;clock_interval_to_deadline(4,kSecondScale,&deadline);
            while(net.alive && net.completed!=generation){
                int result=IOLockSleepDeadline(net.lock,&net.completed,deadline,THREAD_INTERRUPTIBLE);
                if(result==THREAD_TIMED_OUT || result==THREAD_INTERRUPTED){error=ETIMEDOUT;break;}
            }
            if(!error)error=net.alive ? net.error:ENXIO;
        }
        IOLockUnlock(net.lock);
    }
    if(log)IOLog("YukinoXNU: Apple80211 %s type=%u length=%u rc=%d\n",cmd==LK_WIFI_IOS_GET ? "GET":"SET",r.type,r.length,error);
    return result(r.type,cmd==LK_WIFI_IOS_SET,error);
}
static int allocate(const char *name,unsigned unit,const unsigned char *mac,ifnet_t *interface)
{
    ifnet_init_eparams params={};params.ver=IFNET_INIT_CURRENT_VERSION;params.len=sizeof(params);
    params.flags=IFNET_INIT_LEGACY|IFNET_INIT_NX_NOAUTO;
    params.uniqueid=mac;params.uniqueid_len=6;params.name=name;params.unit=unit;
    params.family=IFNET_FAMILY_ETHERNET;params.type=IFT_ETHER;params.subfamily=IFNET_SUBFAMILY_WIFI;
    params.output=output;params.demux=ether_demux;params.add_proto=ether_add_proto;params.del_proto=ether_del_proto;
    params.check_multi=ether_check_multi;params.framer_extended=ether_frameout_extended;
    static const unsigned char broadcast[6]={255,255,255,255,255,255};
    params.broadcast_addr=broadcast;params.broadcast_len=6;params.ioctl=ioctl;params.detach=detached;
    int error=ifnet_allocate_extended(&params,interface);if(error)return error;
    /* DLIL doesn't infer these from family/type. Without addrlen, attach(NULL)
     * creates a zero-length AF_LINK address and set_lladdr(mac,6) returns EINVAL. */
    if((error=ifnet_set_addrlen(*interface,ETHER_ADDR_LEN)) ||
       (error=ifnet_set_hdrlen(*interface,sizeof(ether_header))) ||
       (error=ifnet_set_mtu(*interface,1500)) ||
       (error=ifnet_set_flags(*interface,IFF_BROADCAST|IFF_SIMPLEX|IFF_MULTICAST,0xffff))){
        ifnet_release(*interface);*interface=NULL;
    }
    return error;
}
static int attach(ifnet_t interface,const unsigned char *mac)
{
    sockaddr_dl address={};address.sdl_len=sizeof(address);address.sdl_family=AF_LINK;
    address.sdl_type=IFT_ETHER;address.sdl_alen=ETHER_ADDR_LEN;
    memcpy(LLADDR(&address),mac,ETHER_ADDR_LEN);
    return ifnet_attach(interface,&address);
}
static int failed(int error){net.status.error=error;return error;}
extern "C" int yukino_wifi_network_start(void *provider,const struct lk_wifi_probe *p)
{
    if(!provider || !p || !p->control_ready || !p->device_active || p->nvram_stage!=5 || p->nvram_error)return EINVAL;
    if(net.lock)return EBUSY;
    net.lock=IOLockAlloc();if(!net.lock)return ENOMEM;
    memcpy(net.mac,p->nvram.mac,6);memcpy(net.state.country,p->nvram.country,2);net.state.enabled=1;
    net.status.stage=1;
    int error=allocate("en",0,net.mac,&net.interface);if(error)return failed(error);
    net.status.stage=2;error=attach(net.interface,net.mac);
    if(error){ifnet_release(net.interface);net.interface=NULL;return error;}
    net.status.stage=3;unsigned char actual[6];
    error=ifnet_lladdr_copy_bytes(net.interface,actual,sizeof(actual));
    if(!error && (memcmp(actual,net.mac,6) || ifnet_addrlen(net.interface)!=6 || ifnet_hdrlen(net.interface)!=14))error=EINVAL;
    if(error){yukino_wifi_network_stop();return failed(error);}
    snprintf(net.name,sizeof(net.name),"%s%u",ifnet_name(net.interface),ifnet_unit(net.interface));
    net.service=new IO80211Interface;
    if(!net.service || !net.service->init() || !net.service->attach((IOService *)provider)){
        if(net.service){net.service->release();net.service=NULL;}
        yukino_wifi_network_stop();return failed(ENOMEM);
    }
    net.service->setName(net.name);net.service->setProperty("BSD Name",net.name);
    /* __Apple80211FindService builds IOPropertyMatch{IOInterfaceName:name},
     * not a BSD Name match. Missing it prevents binding before GET12. */
    net.service->setProperty("IOInterfaceName",net.name);
    net.service->setProperty("IOInterfaceNamePrefix","en");
    net.service->setProperty("IOInterfaceUnit",ifnet_unit(net.interface),32);
    net.service->setProperty("IOInterfaceType",IFT_ETHER,32);
    net.service->setProperty("IOInterfaceSubType",IFNET_SUBFAMILY_WIFI,32);
    /* Original iOS __isInfraInterface rejects a service without this role,
     * even when its class and BSD name match. */
    net.service->setProperty("IO80211InterfaceRole","Infrastructure");
    net.service->setProperty("IOBuiltin",true);
    net.service->setProperty("IO80211ControlReady",true);
    net.service->setProperty("IO80211AssociationReady",false);
    net.service->setProperty("IO80211PowerState",1,32);
    OSData *mac=OSData::withBytes(net.mac,6);
    if(mac){net.service->setProperty("IOMACAddress",mac);mac->release();}
    IOLockLock(net.lock);net.alive=true;net.status.stage=4;IOLockUnlock(net.lock);
    net.service->registerService();
    IOLog("YukinoXNU: iOS IO80211Interface %s attached; BSD control ready, link down (station pending)\n",net.name);
    return 0;
}
extern "C" void yukino_wifi_network_status(struct lk_wifi_network_status *status)
{
    if(!status)return;
    if(!net.lock){*status={};return;}
    IOLockLock(net.lock);*status=net.status;IOLockUnlock(net.lock);
}
static IOService *find_interface(const char *name)
{
    OSDictionary *properties=OSDictionary::withCapacity(1),*matching=OSDictionary::withCapacity(1);
    OSString *value=OSString::withCString(name);IOService *found=NULL;
    if(properties && matching && value){
        properties->setObject("IOInterfaceName",value);matching->setObject("IOPropertyMatch",properties);
        found=IOService::copyMatchingService(matching);
    }
    if(value)value->release();if(properties)properties->release();if(matching)matching->release();
    return found;
}
extern "C" int yukino_wifi_network_selftest(void *provider)
{
    /* Explicit QEMU diagnostic only. Actual DLIL/registry APIs, no radio or
     * firmware probe. All temporary interfaces/services are torn down. */
    if(!provider)return EINVAL;
    int old_error=0,error=0;
    for(unsigned pass=0;pass<2;++pass){
        unsigned char mac[6]={2,0,0,0,0,(unsigned char)(pass+1)},actual[6];ifnet_t interface=NULL;
        error=allocate("ywt",pass,mac,&interface);if(error)return error;
        if(!pass){ifnet_set_addrlen(interface,0);ifnet_set_hdrlen(interface,0);}
        error=pass ? attach(interface,mac):ifnet_attach(interface,NULL);
        if(error){ifnet_release(interface);return error;}
        int set_error=ifnet_set_lladdr(interface,mac,6);
        if(!pass){old_error=set_error;if(set_error!=EINVAL)error=EINVAL;}
        else if(set_error || ifnet_addrlen(interface)!=6 || ifnet_hdrlen(interface)!=14 ||
                ifnet_lladdr_copy_bytes(interface,actual,6) || memcmp(actual,mac,6))error=EINVAL;
        if(pass && !error){
            const unsigned sizes[]={40,44,48};
            for(unsigned size:sizes){
                unsigned char request[48]={};
                unsigned long cmd=0xc0006938UL|((unsigned long)size<<16);
                int e=ifnet_ioctl(interface,0,cmd,request);
                if(e || request[16]!=0x80 || request[24]!=1 || request[28]!=0x80 || request[32]!=1)error=EINVAL;
            }
        }
        ifnet_detach(interface);if(error)return error;
    }
    IOLog("YukinoXNU: WiFi BSD selftest PASS old_rc=%d MAC/header=6/14 (no radio)\n",old_error);
    IOLog("YukinoXNU: WiFi media discovery PASS iOS44 native40/48; IEEE80211 link inactive\n");
    IO80211Interface *service=new IO80211Interface;
    if(!service || !service->init() || !service->attach((IOService *)provider)){
        if(service)service->release();return ENOMEM;
    }
    const char *name="ywt-registry";
    service->setName(name);service->setProperty("BSD Name",name);
    service->setProperty("YukinoTestFixture",true);
    service->setProperty("IO80211InterfaceRole","Infrastructure");
    service->registerService(kIOServiceSynchronous);
    IOService *found=find_interface(name);
    if(found){found->release();error=EINVAL;}
    service->setProperty("IOInterfaceName",name);
    found=find_interface(name);
    if(found!=service)error=ENOENT;
    if(found)found->release();
    service->terminate(kIOServiceRequired|kIOServiceSynchronous);service->release();
    if(error)return error;
    IOLog("YukinoXNU: Apple80211 registry binding PASS BSD-only=no-match IOInterfaceName=match (no radio)\n");
    return 0;
}
extern "C" int yukino_wifi_network_request(unsigned *enabled)
{
    if(!net.lock || !enabled)return 0;
    IOLockLock(net.lock);int request=net.alive && net.pending;
    if(request){*enabled=net.requested;net.pending=false;net.inflight=true;}
    IOLockUnlock(net.lock);return request;
}
extern "C" void yukino_wifi_network_complete(int error,unsigned enabled)
{
    if(!net.lock)return;
    IOLockLock(net.lock);
    if(net.inflight){net.error=error ? EIO:0;
        if(!error)net.state.enabled=enabled;
        net.inflight=false;net.completed=net.generation;IOLockWakeup(net.lock,&net.completed,false);}
    IOLockUnlock(net.lock);
    if(!error && net.service)net.service->setProperty("IO80211PowerState",enabled,32);
}
extern "C" void yukino_wifi_network_stop(void)
{
    if(!net.lock)return;
    IOLockLock(net.lock);net.alive=false;net.pending=false;net.error=ENXIO;
    IOLockWakeup(net.lock,&net.completed,false);IOLockUnlock(net.lock);
    if(net.service){net.service->setProperty("IO80211ControlReady",false);
        net.service->terminate();net.service->release();net.service=NULL;}
    if(net.interface){ifnet_detach(net.interface);net.interface=NULL;}
}
