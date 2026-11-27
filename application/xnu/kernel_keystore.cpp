/*
MIT License

Copyright (c) 2026 dipa-studio

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

 * iOS 16.7 ABI selectors and DER state format adapted from ios-sweet
 * 45263bee51df, patch 0038 and 0055. This is an opt-in unprotected test
 * service, not SEP, persistent key storage or a cryptographic provider.
 */
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <lk/xnu_user_memory.h>
#include <lk/xnu_keybag_state.h>
#include <pexpert/pexpert.h>
#include <sys/proc.h>

class AppleKeyStore : public IOService {
    OSDeclareDefaultStructors(AppleKeyStore);
public:
    bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(AppleKeyStore, IOService);
bool AppleKeyStore::start(IOService *provider)
{
    int ios=0,test=0;
    if(!PE_parse_boot_argn("yukino-ios-userland",&ios,sizeof(ios)) || ios!=1 ||
       !PE_parse_boot_argn("yukino-aks-test",&test,sizeof(test)) || test!=1 ||
       !IOService::start(provider))return false;
    setProperty(kIOUserClientClassKey,"AppleKeyStoreUserClient");
    registerService();
    IOLog("YukinoXNU: AppleKeyStore test service, no passcode (MKB=3); no SEP or protected keys\n");
    return true;
}
class AppleKeyStoreUserClient : public IOUserClient {
    OSDeclareDefaultStructors(AppleKeyStoreUserClient);
    bool administrator,audit,state_logged;
public:
    bool initWithTask(task_t,void *,UInt32,OSDictionary *) APPLE_KEXT_OVERRIDE;
    IOReturn clientClose(void) APPLE_KEXT_OVERRIDE;
    IOReturn externalMethod(uint32_t,IOExternalMethodArguments *,IOExternalMethodDispatch *,
                           OSObject *,void *) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(AppleKeyStoreUserClient,IOUserClient);
bool AppleKeyStoreUserClient::initWithTask(task_t task,void *security,UInt32 type,OSDictionary *props)
{
    if(type || !task || !IOUserClient::initWithTask(task,security,type,props))return false;
    administrator=clientHasPrivilege(task,kIOClientPrivilegeAdministrator)==kIOReturnSuccess;
    int enabled=0;PE_parse_boot_argn("yukino-aks-audit",&enabled,sizeof(enabled));
    audit=enabled==1;state_logged=false;
    if(audit){
        char name[32]={0};proc_name(proc_selfpid(),name,sizeof(name));
        IOLog("YukinoXNU: AKS client %s mode=%s\n",name,administrator ? "administrator":"state-only");
    }
    return true;
}
IOReturn AppleKeyStoreUserClient::clientClose(void)
{terminate();return kIOReturnSuccess;}
static IOReturn state_out(IOExternalMethodArguments *a)
{
    uint8_t data[128];unsigned n=lk_xnu_test_keybag_state(data,sizeof(data));
    if(!n)return kIOReturnNoSpace;
    if(a->structureOutputDescriptor){
        if(a->structureOutputDescriptor->getLength()<n)return kIOReturnNoSpace;
        if(a->structureOutputDescriptor->getLength()>4096)return kIOReturnBadArgument;
        YukinoUserMemory output(a->structureOutputDescriptor,kIODirectionIn);
        if(output.status()!=kIOReturnSuccess)return output.status();
        if(a->structureOutputDescriptor->writeBytes(0,data,n)!=n)return kIOReturnVMError;
        a->structureOutputDescriptorSize=n;
    }else{
        if(!a->structureOutput || a->structureOutputSize<n)return kIOReturnNoSpace;
        memcpy(a->structureOutput,data,n);a->structureOutputSize=n;
    }
    a->scalarOutputCount=0;return kIOReturnSuccess;
}
IOReturn AppleKeyStoreUserClient::externalMethod(uint32_t selector,IOExternalMethodArguments *a,
        __unused IOExternalMethodDispatch *dispatch,__unused OSObject *target,__unused void *reference)
{
    if(!a || a->asyncWakePort || a->scalarInputCount>8 || a->scalarOutputCount>8 ||
       (a->scalarInputCount && !a->scalarInput) || (a->scalarOutputCount && !a->scalarOutput))
        return kIOReturnBadArgument;
    if(!administrator && !lk_xnu_test_keybag_public_selector(selector))return kIOReturnNotPrivileged;
    switch(selector){
    case 14: // get system bag; handle zero is the test device bag
    case 7:  // lock state: unlocked since boot
    case 103: // notification state is set
        if(a->scalarOutputCount<1)return kIOReturnNoSpace;
        a->scalarOutput[0]=selector==7 ? LK_XNU_TEST_AKS_STATE:selector==103 ? 1:0;
        a->scalarOutputCount=1;a->structureOutputSize=0;return kIOReturnSuccess;
    case 17:case 35:{
        IOReturn result=state_out(a);
        if(audit && !state_logged){
            state_logged=true;char name[32]={0};proc_name(proc_selfpid(),name,sizeof(name));
            IOLog("YukinoXNU: AKS query %s selector=%u result=0x%x ss=%u sls=%u\n",name,selector,result,
                LK_XNU_TEST_AKS_STATE,LK_XNU_TEST_MKB_NO_PASSCODE);
        }
        return result;
    }
    case 0:case 9:case 12: // open and unlock the unprotected test bag
    case 26:case 27:case 101:case 102:case 55: // volatile assertions/notifications
        a->scalarOutputCount=0;a->structureOutputSize=0;return kIOReturnSuccess;
    default:
        // No create/load/save/lock/wrap/unwrap success without implementation.
        IOLog("YukinoXNU: AKS test selector=%u unsupported\n",selector);
        return kIOReturnUnsupported;
    }
}
