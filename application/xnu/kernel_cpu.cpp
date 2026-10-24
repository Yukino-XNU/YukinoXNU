/* Single-CPU IOKit registration; timer and self-IPIs use the native GIC. */
#include <IOKit/IOCPU.h>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSNumber.h>
#include <kern/clock.h>
#include <kern/processor.h>
#include <mach/mach_time.h>
extern "C" {
#include <lk/xnu_irq.h>
}

class YukinoCPU : public IOCPU {
    OSDeclareDefaultStructors(YukinoCPU);
    const OSSymbol *cpuName = NULL;
public:
    bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    void free(void) APPLE_KEXT_OVERRIDE;
    void initCPU(bool boot) APPLE_KEXT_OVERRIDE;
    void quiesceCPU(void) APPLE_KEXT_OVERRIDE;
    kern_return_t startCPU(vm_offset_t, vm_offset_t) APPLE_KEXT_OVERRIDE;
    void haltCPU(void) APPLE_KEXT_OVERRIDE;
    void signalCPU(IOCPU *target) APPLE_KEXT_OVERRIDE;
    const OSSymbol *getCPUName(void) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(YukinoCPU, IOCPU);

bool YukinoCPU::start(IOService *provider)
{
    const ml_topology_info_t *topology = ml_get_topology_info();
    const ml_topology_cpu_t *cpu = topology->boot_cpu;
    OSNumber *logical = OSDynamicCast(OSNumber, provider->getProperty("logical-cpu-id"));
    OSData *reg = OSDynamicCast(OSData, provider->getProperty("reg"));
    uint64_t physical = 0;
    if (!logical || !reg || (reg->getLength() != 4 && reg->getLength() != 8)) return false;
    memcpy(&physical, reg->getBytesNoCopy(), reg->getLength());
    if (physical != cpu->phys_id || logical->unsigned32BitValue() != cpu->cpu_id) return false;
    if (topology->num_cpus != 1) panic("YukinoXNU: IOKit CPU bring-up requires cpus=1");
    if (!IOCPU::start(provider)) return false;
    cpuName = OSSymbol::withCStringNoCopy("ARM64 boot CPU");
    if (!cpuName) return false;
    setCPUNumber(cpu->cpu_id);
    ml_processor_info_t info = {};
    info.cpu_id = reinterpret_cast<cpu_id_t>(this);
    info.phys_id = cpu->phys_id;
    info.log_id = cpu->cpu_id;
    info.cluster_id = cpu->cluster_id;
    info.cluster_type = cpu->cluster_type;
    info.l2_cache_id = cpu->l2_cache_id;
    info.l2_cache_size = cpu->l2_cache_size;
    info.l3_cache_id = cpu->l3_cache_id;
    info.l3_cache_size = cpu->l3_cache_size;
    perfmon_interrupt_handler_func pmi = NULL;
    kern_return_t status = ml_processor_register(&info, &machProcessor, &ipi_handler, &pmi);
    if (status != KERN_SUCCESS || pmi) panic("YukinoXNU: boot CPU registration failed: %d", status);
    status = processor_start(machProcessor);
    if (status != KERN_SUCCESS || getCPUState() != kIOCPUStateRunning)
        panic("YukinoXNU: boot CPU startup failed: %d", status);
    ml_cpu_init_completed();
    cpusRunning();
    registerService();
    IOService::publishResource(gIOAllCPUInitializedKey, kOSBooleanTrue);
    ml_set_max_cpus(topology->max_cpu_id + 1);
    IOLog("YukinoXNU: boot CPU registered; native SGI self-test passed\n");
    return true;
}

void YukinoCPU::free(void) { OSSafeReleaseNULL(cpuName); IOCPU::free(); }
void YukinoCPU::initCPU(bool boot)
{
    if (!boot) panic("YukinoXNU: CPU resume unavailable");
    assert(cpu_number() == (int)getCPUNumber() && ml_get_interrupts_enabled());
    ml_broadcast_cpu_event(CPU_BOOTED, getCPUNumber());
    uint64_t deadline;
    nanoseconds_to_deadline(NSEC_PER_SEC, &deadline);
    signalCPU(this);
    while (!ml_cpu_signal_is_enabled()) {
        if (mach_absolute_time() > deadline) panic("YukinoXNU: native SGI self-test timed out");
        __asm__ volatile("yield");
    }
    setCPUState(kIOCPUStateRunning);
}

void YukinoCPU::signalCPU(IOCPU *target)
{
    if (target != this || cpu_number() != (int)getCPUNumber())
        panic("YukinoXNU: secondary CPU signalling unavailable");
    yukino_send_self_ipi();
}
kern_return_t YukinoCPU::startCPU(vm_offset_t, vm_offset_t) { return KERN_NOT_SUPPORTED; }
void YukinoCPU::quiesceCPU(void) { panic("YukinoXNU: CPU quiesce unavailable"); }
void YukinoCPU::haltCPU(void) { panic("YukinoXNU: CPU halt unavailable"); }
const OSSymbol *YukinoCPU::getCPUName(void) { return cpuName; }
