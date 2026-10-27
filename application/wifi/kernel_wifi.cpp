/* Native hardware bring-up service. This is NOT an IO80211 network interface. */
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <kern/thread.h>
#include <libkern/OSAtomic.h>
#include <pexpert/pexpert.h>
#include <pexpert/device_tree.h>
extern "C" {
#include <lk/wifi.h>
#include <lk/xnu_wifi.h>
unsigned long ml_io_map(unsigned long,unsigned long);
}
static volatile UInt32 wifiClaimed;
class YukinoWiFiHardware:public IOService {
    OSDeclareDefaultStructors(YukinoWiFiHardware);
    static void run(void *arg,wait_result_t) {
        YukinoWiFiHardware *self=(YukinoWiFiHardware *)arg;
        IOSleep(5000);
        struct lk_wifi_probe s={};DTEntry node;const void *value;unsigned length;
        struct lk_wifi_bundle bundle;struct lk_wifi_image ram,patch;
        s.stage=1;s.error=-1;
        if(SecureDTLookupEntry(NULL,"/yukino-wifi",&node)!=kSuccess ||
           SecureDTGetProperty(node,"firmware",&value,&length)!=kSuccess || length!=16)goto done;
        {lk_u64 r[2];memcpy(r,value,16);
            if(r[0]<0x40000000 || r[0]>=0x80000000 || r[1]<128 || r[1]>8*1024*1024 || r[1]>0x80000000-r[0])goto done;
            const void *p=(const void *)ml_io_map(r[0],r[1]);
            s.stage=2;
            if(!p || lk_wifi_bundle_open(p,r[1],&bundle) ||
               lk_wifi_connac_image(bundle.files[LK_WIFI_RAM-1].data,bundle.files[LK_WIFI_RAM-1].size,&ram) ||
               lk_wifi_connac_patch(bundle.files[LK_WIFI_PATCH-1].data,bundle.files[LK_WIFI_PATCH-1].size,&patch))goto done;
        }
        self->setProperty("FirmwareContainerValidated",true);
        self->setProperty("RAMRegions",ram.count,32);self->setProperty("PatchRegions",patch.count,32);
        IOLog("YukinoXNU: MT6639 firmware RAM regions=%u format=%u patch regions=%u (not downloaded)\n",ram.count,ram.format,patch.count);
        yukino_ui_wifi("WIFI: firmware checked; probing PCIe0 (network pending)");
        s.error=yukino_wifi_board_probe(&s,&bundle);
    done:
        self->setProperty("ProbeStage",s.stage,32);self->setProperty("ProbeError",(unsigned)s.error,32);
        self->setProperty("PCIVendor",s.vendor,32);self->setProperty("PCIDevice",s.device,32);
        self->setProperty("InheritedPowerPins",s.inherited,32);
        self->setProperty("LinkStatus",s.link,32);self->setProperty("FirmwareSyncRegister",s.sync,32);
        self->setProperty("ROMCodeIndex",s.rom,32);
        self->setProperty("FirmwareBootTestPassed",s.boot_test!=0);
        self->setProperty("NativeDMATransmits",s.tx,32);self->setProperty("NativeDMAReceives",s.rx,32);
        self->setProperty("RXDescriptorsObserved",s.rx_done,32);
        self->setProperty("RXValidationCode",s.rx_error,32);self->setProperty("RXDMALength",s.rx_bytes,32);
        self->setProperty("RXDeclaredLength",s.rx_declared,32);self->setProperty("RXEventHeader",s.rx_header,32);
        self->setProperty("FirmwareBytesTransferred",s.transferred,32);self->setProperty("PowerPinState",s.power,32);
        char line[112];
        snprintf(line,sizeof(line),"WIFI st=%u rc=%d D=%u F=%u TX=%u RX=%u boot=%u S=%x",s.stage,s.error,s.dma_stage,s.download_stage,s.tx,s.rx,s.boot_test,s.sync);
        if(s.error && s.rx_done)snprintf(line,sizeof(line),"WIFI st=%u rc=%d D=%u S=%x N=%u/%u H=%x E=%x v=%u",
            s.stage,s.error,s.dma_stage,s.sync,s.rx_bytes,s.rx_declared,s.rx_header,s.rx_event,s.rx_error);
        IOLog("YukinoXNU: %s; radio reset after bring-up, networking not active\n",line);yukino_ui_wifi(line);
        self->release();
    }
public:
    bool start(IOService *provider) APPLE_KEXT_OVERRIDE {
        int enabled=0;DTEntry node;
        if(!PE_parse_boot_argn("yukino-wifi-probe",&enabled,sizeof(enabled)) || enabled!=1 ||
           SecureDTLookupEntry(NULL,"/yukino-wifi",&node)!=kSuccess || !IOService::start(provider))return false;
        if(!OSCompareAndSwap(0,1,&wifiClaimed))return false;
        setName("YukinoWiFiHardware");setProperty("WiFiNetworkingReady",false);
        retain();thread_t thread;
        if(kernel_thread_start(run,this,&thread)!=KERN_SUCCESS){OSCompareAndSwap(1,0,&wifiClaimed);release();return false;}
        thread_deallocate(thread);registerService();return true;
    }
};
OSDefineMetaClassAndStructors(YukinoWiFiHardware,IOService);
