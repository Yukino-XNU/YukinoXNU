#include <IOKit/pwr_mgt/IOPMPowerSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSNumber.h>
extern "C" {
#include <lk/xnu_power.h>
}

/* Native IOPMPowerSource notifications, backed exclusively by actual I2C
 * measurements. The standard service class also serves iOS battery clients. */
class AppleSmartBattery:public IOPMPowerSource {
    OSDeclareDefaultStructors(AppleSmartBattery);
    IOWorkLoop *loop;
    IOTimerEventSource *timer;
    unsigned errors;
    void number(const char *name,unsigned value) {
        const OSSymbol *key=OSSymbol::withCString(name);OSNumber *n=OSNumber::withNumber(value,32);
        if(key && n)setPSProperty(key,n);
        if(key)key->release();if(n)n->release();
    }
    void boolean(const char *name,bool value) {
        const OSSymbol *key=OSSymbol::withCString(name);
        if(key){setPSProperty(key,value ? kOSBooleanTrue:kOSBooleanFalse);key->release();}
    }
    bool refresh(void) {
        struct lk_battery_sample s;
        if(yukino_power_sample(&s)){
            boolean("YukinoDataValid",false);setIsCharging(false);
            if(errors++<4)IOLog("YukinoXNU: battery sample failed; charge stop requested\n");
            updateStatus();return false;
        }
        errors=0;boolean("YukinoDataValid",true);
        setBatteryInstalled(true);setExternalConnected(s.external!=0);
        setExternalChargeCapable(s.external && s.charger_state!=15 && s.charger_state!=8);
        setIsCharging(s.charging!=0);boolean("FullyCharged",s.full!=0);
        /* iOS publishes percentage-facing capacity plus raw physical mAh. */
        setCurrentCapacity(s.soc);setMaxCapacity(100);
        number("AppleRawCurrentCapacity",s.remaining_mah);number("AppleRawMaxCapacity",s.full_mah);
        number("DesignCapacity",s.design_mah);setCycleCount(s.cycles);
        setVoltage(s.voltage_mv);setAmperage(s.current_ma);
        number("InstantAmperage",(unsigned)s.current_ma);number("AverageAmperage",(unsigned)s.average_ma);
        number("Temperature",(unsigned)(s.temperature_decic+2730));
        number("YukinoChargerState",s.charger_state);number("YukinoInputLimitMA",s.input_limit_ma);
        setAtWarnLevel(s.soc<=10);setAtCriticalLevel(s.soc<=3);
        setTimeRemaining(s.current_ma<0 ? (int)((lk_u64)s.remaining_mah*60/(unsigned)-s.current_ma):-1);
        updateStatus();return true;
    }
    static void fired(OSObject *owner,IOTimerEventSource *sender) {
        ((AppleSmartBattery *)owner)->refresh();sender->setTimeoutMS(2000);
    }
public:
    bool start(IOService *provider) APPLE_KEXT_OVERRIDE {
        if(yukino_power_open()!=0 || !IOPMPowerSource::start(provider))return false;
        loop=IOWorkLoop::workLoop();if(!loop)return false;
        timer=IOTimerEventSource::timerEventSource(this,&AppleSmartBattery::fired);
        if(!timer || loop->addEventSource(timer)!=kIOReturnSuccess || !refresh())return false;
        setName("AppleSmartBattery");setProperty("YukinoBatteryBackend","BQ28Z610 / MT6375");
        timer->setTimeoutMS(2000);registerService();
        IOLog("YukinoXNU: BQ28Z610 battery and MT6375 ordinary charging ready\n");return true;
    }
    void free(void) APPLE_KEXT_OVERRIDE {
        if(timer){timer->cancelTimeout();if(loop)loop->removeEventSource(timer);timer->release();}
        if(loop)loop->release();IOPMPowerSource::free();
    }
};
OSDefineMetaClassAndStructors(AppleSmartBattery,IOPMPowerSource);
