#include "services/restore_service.h"
#include <LittleFS.h>
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
uint32_t testClock = 0;
TestSerial Serial;
TestFS LittleFS;

RestorePlan example() {
    RestorePlan p;
    p.enabled = true;
    p.count = 4;
    const uint32_t codes[] = {0xFFA25D, 0xFF7A85, 0xFF10EF, 0xFF10EF};
    for (uint8_t i=0; i<p.count; ++i) {
        p.steps[i].code = codes[i]; p.steps[i].delay_ms = i?500:0;
    }
    return p;
}
void tick(RestoreService& s,uint32_t now) { testClock=now; s.loop(); }
int main() {
    IRService ir;
    RestoreService service(ir);
    service.begin(false);
    assert(!service.busy() && !service.save(example()));
    service.begin(true);
    assert(!service.busy() && !std::strcmp(service.bootStatus(),"no_plan"));
    auto p=example();
    auto bad=p; bad.count=9; assert(!service.save(bad));
    bad=p; bad.count=0; assert(!service.save(bad));
    bad=p; bad.boot_delay_ms=999; assert(!service.save(bad));
    bad=p; bad.steps[0].delay_ms=5001; assert(!service.save(bad));
    bad=p; bad.steps[0].delay_ms=5000; bad.steps[1].delay_ms=4000; assert(!service.save(bad));

    assert(service.save(p)); assert(LittleFS.writes==1);
    assert(service.save(p)); assert(LittleFS.writes==1);
    assert(!service.busy()); service.loop(); assert(ir.transmissions.empty());
    auto old=LittleFS.files["/restore.bin"];
    auto off=p; off.count=1; off.steps[0].code=0xFFE21D;
    LittleFS.shortWrite=true; assert(!service.save(off)); LittleFS.shortWrite=false;
    assert(LittleFS.files["/restore.bin"]==old);
    LittleFS.failRename=true; assert(!service.save(off)); LittleFS.failRename=false;
    assert(LittleFS.files["/restore.bin"]==old);
    LittleFS.failOpen=true; assert(!service.save(off)); LittleFS.failOpen=false;
    assert(LittleFS.files["/restore.bin"]==old);

    // Reboot, run exactly once with delays measured from completion.
    testClock=100;
    RestoreService boot(ir); boot.begin(true);
    assert(boot.busy() && boot.bootCount()==4 && !boot.save(off));
    tick(boot,5099); assert(ir.transmissions.empty());
    tick(boot,5100); assert(ir.transmissions.size()==1);
    tick(boot,5667); assert(ir.transmissions.size()==1);
    tick(boot,5668); assert(ir.transmissions.size()==2);
    tick(boot,6236); assert(ir.transmissions.size()==3);
    tick(boot,6804); assert(ir.transmissions.size()==4);
    assert((ir.transmissions==std::vector<uint32_t>{0xFFA25D,0xFF7A85,0xFF10EF,0xFF10EF}));
    assert(!boot.busy() && boot.sent()==4 && !std::strcmp(boot.bootStatus(),"transmitted"));
    tick(boot,999999); assert(ir.transmissions.size()==4);

    // An OFF plan and a wraparound in millis().
    assert(boot.bootPowerCode()==0xFFA25D);
    assert(boot.save(off));
    assert(boot.bootPowerCode()==0xFFA25D); // Saved plan changes must not rewrite the boot outcome.
    testClock=std::numeric_limits<uint32_t>::max()-1000;
    RestoreService offBoot(ir); offBoot.begin(true);
    tick(offBoot,3998); assert(ir.transmissions.size()==4);
    tick(offBoot,3999); assert(ir.transmissions.size()==5 && ir.transmissions.back()==0xFFE21D);
    assert(!offBoot.busy());
    assert(offBoot.bootPowerCode()==0xFFE21D);

    off.enabled=false; assert(offBoot.save(off));
    RestoreService disabled(ir); disabled.begin(true);
    assert(!disabled.busy() && !std::strcmp(disabled.bootStatus(),"disabled"));
    assert(disabled.bootPowerCode()==0);

    // A corrupt committed record must never send; a temporary file is ignored.
    LittleFS.files["/restore.bin"][20]^=1;
    RestoreService corrupt(ir); corrupt.begin(true);
    assert(!corrupt.busy() && !std::strcmp(corrupt.fileStatus(),"invalid"));
    tick(corrupt,1000000); assert(ir.transmissions.size()==5);
    LittleFS.files["/restore.tmp"]=old;
    LittleFS.remove("/restore.bin");
    RestoreService tempOnly(ir); tempOnly.begin(true);
    assert(!tempOnly.busy() && !std::strcmp(tempOnly.fileStatus(),"missing"));
    assert(tempOnly.save(p));
    // MQTT payload decode and persistence preserve local enable/delay.
    RestorePlan decoded;
    const char* packed = "00FFA25D000000FF7A8501F400FF10EF01F400FF10EF01F4";
    assert(RestoreService::decodeSteps(packed, std::strlen(packed), decoded));
    assert(decoded.count==4 && decoded.steps[3].code==0xFF10EF && decoded.steps[3].delay_ms==500);
    assert(!RestoreService::decodeSteps("",0,decoded));
    assert(!RestoreService::decodeSteps("00FF10EZ0000",12,decoded));
    assert(!RestoreService::decodeSteps("00FF10EF1389",12,decoded));
    assert(!RestoreService::decodeSteps("00FF10EF138800FF10EF1388",24,decoded));
    assert(RestoreService::decodeSteps("00FFE21D0000",12,decoded));
    auto custom = p; custom.enabled=false; custom.boot_delay_ms=7000;
    assert(tempOnly.save(custom));
    assert(tempOnly.saveSteps(decoded));
    assert(!tempOnly.plan().enabled && tempOnly.plan().boot_delay_ms==7000);
    assert(tempOnly.plan().count==1 && tempOnly.plan().steps[0].code==0xFFE21D);
    auto writes = LittleFS.writes;
    assert(tempOnly.saveSteps(decoded) && LittleFS.writes==writes);
    custom.enabled=true; assert(tempOnly.save(custom));
    assert(tempOnly.saveSteps(decoded) && tempOnly.plan().enabled && tempOnly.plan().boot_delay_ms==7000);
    assert(ir.transmissions.size()==5);
    // Stage 20: configure only changes policy, clear only changes saved plan.
    char encoded[RESTORE_MAX_STEPS * 12 + 1] = {};
    assert(RestoreService::encodeSteps(tempOnly.plan(), encoded, sizeof(encoded)));
    assert(std::strcmp(encoded,"00FFE21D0000")==0);
    assert(!RestoreService::encodeSteps(tempOnly.plan(), encoded, 12));
    assert(tempOnly.configure(false, 1000));
    assert(!tempOnly.plan().enabled && tempOnly.plan().boot_delay_ms==1000);
    assert(tempOnly.plan().steps[0].code==0xFFE21D);
    assert(tempOnly.configure(true, 30000));
    assert(!tempOnly.configure(true, 999));
    writes = LittleFS.writes;
    assert(tempOnly.configure(true, 30000) && LittleFS.writes==writes);
    LittleFS.failRename=true;
    assert(!tempOnly.clear() && tempOnly.plan().enabled && tempOnly.plan().count==1);
    LittleFS.failRename=false;
    assert(tempOnly.clear() && !tempOnly.plan().enabled && tempOnly.plan().count==0);
    assert(tempOnly.plan().boot_delay_ms==30000);
    assert(RestoreService::encodeSteps(tempOnly.plan(), encoded, sizeof(encoded)) && !encoded[0]);
    assert(!tempOnly.configure(true, 5000));
    assert(tempOnly.saveSteps(decoded) && !tempOnly.plan().enabled && tempOnly.plan().count==1);
    RestoreService afterClear(ir); afterClear.begin(true);
    assert(!afterClear.busy() && !afterClear.plan().enabled && afterClear.plan().count==1);
    auto maxPlan = p; maxPlan.count=RESTORE_MAX_STEPS;
    for (uint8_t i=0; i<maxPlan.count; ++i) {
        maxPlan.steps[i].code=0xFFFFFFFF; maxPlan.steps[i].delay_ms=1000;
    }
    assert(RestoreService::encodeSteps(maxPlan, encoded, sizeof(encoded)) && std::strlen(encoded)==96);
    assert(!RestoreService::encodeSteps(maxPlan, encoded, 96));
    assert(RestoreService::decodeSteps(encoded, std::strlen(encoded), decoded) && decoded.count==8);
    assert(ir.transmissions.size()==5);
    std::cout << "Restore tests passed: validation, no-op save, failed writes, timing, OFF, wraparound, disabled, CRC, temp file and unavailable storage.\n";
}
