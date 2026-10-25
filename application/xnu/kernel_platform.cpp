/* Native ADT platform glue. Device identity and resources remain in the ADT. */
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>

class YukinoPlatformExpert : public IODTPlatformExpert {
    OSDeclareDefaultStructors(YukinoPlatformExpert);
public:
    bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    void processTopLevel(IORegistryEntry *root) APPLE_KEXT_OVERRIDE;
    const char *deleteList(void) APPLE_KEXT_OVERRIDE;
    const char *excludeList(void) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(YukinoPlatformExpert, IODTPlatformExpert);

bool YukinoPlatformExpert::start(IOService *provider)
{
    if (!IODTPlatformExpert::start(provider)) return false;
    registerService();
    IOLog("YukinoXNU: native ADT platform registered\n");
    return true;
}

const char *YukinoPlatformExpert::deleteList(void) { return "()"; }
const char *YukinoPlatformExpert::excludeList(void)
{
    return "('chosen', 'defaults', 'cpus', 'options')";
}

void YukinoPlatformExpert::processTopLevel(IORegistryEntry *root)
{
    /* Publish actual CPU nubs without requiring Apple's NVRAM /options node. */
    IORegistryEntry *cpus = root->childFromPath("cpus", gIODTPlane);
    if (cpus) {
        createNubs(this, IODTFindMatchingEntries(cpus, kIODTExclusive, NULL));
        cpus->release();
    }
    createNubs(this, IODTFindMatchingEntries(root, kIODTExclusive, excludeList()));
    IORegistryEntry *armio=root->childFromPath("arm-io",gIODTPlane);
    if(armio){
        createNubs(this,IODTFindMatchingEntries(armio,kIODTExclusive,"('gic', 'uart0')"));
        armio->release();
    }
}
