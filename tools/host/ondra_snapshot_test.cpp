#include "ondra_test_support.h"

struct Chunk { std::string type; size_t header, data; uint32_t size; };
static std::vector<Chunk> chunks(const std::vector<uint8_t> &file) {
    std::vector<Chunk> list;
    size_t offset=32;
    for (uint32_t k=0; k<esnap_u32(file.data()+20); ++k) {
        uint32_t size=esnap_u32(file.data()+offset+12);
        list.push_back({std::string((const char*)file.data()+offset,4),offset,offset+24,size});
        offset+=24+size;
    }
    assert(offset==file.size()); return list;
}
static Chunk find(const std::vector<uint8_t> &file,const char *type) {
    for (const auto &c:chunks(file)) if (c.type==type) return c;
    assert(false); return {};
}
static void file_crc(std::vector<uint8_t> &file) {
    esnap_put32(file.data()+24,(uint32_t)file.size());
    esnap_put32(file.data()+28,esnap_crc32(UINT32_MAX,file.data()+32,file.size()-32)^UINT32_MAX);
}
static void chunk_crc(std::vector<uint8_t> &file,const char *type) {
    Chunk c=find(file,type);
    esnap_put32(file.data()+c.header+20,esnap_crc32(UINT32_MAX,file.data()+c.data,c.size)^UINT32_MAX);
    file_crc(file);
}
static uint32_t ram_crc(void) { return esnap_crc32(UINT32_MAX,ondra_ram(),65536); }
static void unchanged_load(const char *path) {
    z80_snapshot_state_t before={},after={}; ondra_bus_state_t bus={},later={};
    sn76489_snapshot_t sound={},next={}; uint64_t ticks,frames,ticks2,frames2;
    z80_get_snapshot_state(&before); ondra_bus_get_state(&bus); sn76489_get_snapshot(&sound);
    ondra_snapshot_get_time(&ticks,&frames);
    uint32_t crc=ram_crc(); const uint8_t *rom=ondra_bus_rom_pointer();
    unsigned stops=stopped;
    assert(!ondra_snapshot_load(path));
    z80_get_snapshot_state(&after); ondra_bus_get_state(&later); sn76489_get_snapshot(&next);
    ondra_snapshot_get_time(&ticks2,&frames2);
    assert(!memcmp(&before,&after,sizeof before) && crc==ram_crc() && rom==ondra_bus_rom_pointer());
    assert(!memcmp(&bus,&later,sizeof bus) && !memcmp(&sound,&next,sizeof sound));
    assert(ticks==ticks2 && frames==frames2 && stops==stopped && !suspended);
}
static void bad(std::vector<uint8_t> data) {
    write_file(root+"/ondra/esnaps/bad.esnap",data);
    unchanged_load("/ondra/esnaps/bad.esnap");
}
static void check_state(const std::vector<uint8_t> &input) {
    ondra_snapshot_state_t expected={};
    for(const auto &c:chunks(input))
        if(c.type!="RAM " && c.type!="ROM " && c.type!="META")
            assert(ondra_esnap_decode(c.type.c_str(),input.data()+c.data,c.size,&expected));
    Chunk ram=find(input,"RAM "),rom=find(input,"ROM ");
    assert(!memcmp(ondra_ram(),input.data()+ram.data,65536));
    z80_snapshot_state_t cpu={}; z80_get_snapshot_state(&cpu);
    assert(!memcmp(&cpu,&expected.cpu,sizeof cpu));
    ondra_bus_state_t bus={}; ondra_bus_get_state(&bus);
    assert(!memcmp(&bus,&expected.bus,sizeof bus));
    sn76489_snapshot_t sound={}; sn76489_get_snapshot(&sound);
    if(expected.has_psg) assert(!memcmp(&sound,&expected.psg,sizeof sound));
    uint64_t ticks,frames; ondra_snapshot_get_time(&ticks,&frames);
    assert(ticks==expected.master_tstates && frames==expected.total_frames);
    assert(ondra_snapshot_paused()==expected.paused);
    std::vector<uint8_t> mapped(16384); ondra_bus_read_rom(0,mapped.data(),mapped.size());
    assert(!memcmp(mapped.data(),input.data()+rom.data,16384));
}
int main(int argc,char **argv) {
    ::mkdir(root.c_str(),0700); ::mkdir((root+"/ondra").c_str(),0700);
    ::mkdir((root+"/ondra/esnaps").c_str(),0700);
    assert((esnap_crc32(UINT32_MAX,"123456789",9)^UINT32_MAX)==0xCBF43926u);
    sn76489_audio_init(7); assert(video_init(ondra_machine.video)); ondra_machine.boot();
    // Nonzero byte/word/alternate CPU state, Q32 phase endpoints, 64-bit time.
    z80_snapshot_state_t initial={}; z80_get_snapshot_state(&initial);
    initial.registers.a=0xFF; initial.registers.f=0xA5; initial.registers.f_prime=0x5A;
    initial.registers.a_prime=0x91; initial.registers.b=0xC3; initial.registers.l_prime=0x6E;
    initial.registers.ix=0x1234; initial.registers.iy=0xFEDC; initial.registers.r=0x81;
    z80_set_snapshot_state(&initial);
    sn76489_snapshot_t synth={}; sn76489_get_snapshot(&synth);
    synth.registers[0]=1023; synth.registers[2]=301; synth.registers[4]=152;
    synth.registers[1]=5; synth.registers[3]=3; synth.registers[5]=5;
    synth.registers[6]=2; synth.latched_register=7;
    synth.tone_phases[0]=0; synth.tone_phases[1]=0x7FFFFFFFu; synth.tone_phases[2]=UINT32_MAX;
    synth.noise_phase=UINT32_MAX; synth.noise_shift_register=0x1FFFFu;
    synth.write_count=UINT32_MAX; synth.last_write=255; sn76489_set_snapshot(&synth);
    ondra_snapshot_set_time((UINT64_C(1)<<48)+456,(UINT64_C(1)<<40)+123);
    SD.remove("/ondra/esnaps/native.esnap"); assert(ondra_snapshot_save("/ondra/esnaps/native.esnap"));
    std::vector<uint8_t> input=read_file(argc>1?argv[1]:root+"/ondra/esnaps/native.esnap");
    write_file(root+"/ondra/esnaps/input.esnap",input);
    sn76489_audio_suspend(); assert(ondra_snapshot_load("/ondra/esnaps/input.esnap")); check_state(input);
    sn76489_snapshot_t sound={},resumed={}; sn76489_get_snapshot(&sound);
    sn76489_audio_resume(); sn76489_get_snapshot(&resumed); assert(!memcmp(&sound,&resumed,sizeof sound));
    SD.remove("/ondra/esnaps/native.esnap"); assert(ondra_snapshot_save("/ondra/esnaps/native.esnap"));
    assert(!ondra_snapshot_save("/ondra/esnaps/native.esnap"));
    std::vector<uint8_t> native=read_file(root+"/ondra/esnaps/native.esnap");
    for(const auto &c:chunks(input)) {
        if(c.type=="META" || c.type=="EXEC") continue;
        Chunk saved=find(native,c.type.c_str()); assert(c.size==saved.size);
        assert(!memcmp(input.data()+c.data,native.data()+saved.data,c.size));
    }
    auto corrupt=input; corrupt.back()^=1; bad(corrupt);
    corrupt=input; corrupt[8]=2; bad(corrupt);
    corrupt=input; corrupt[12]=33; bad(corrupt);
    corrupt=input; corrupt[14]=25; bad(corrupt);
    corrupt=input; corrupt.resize(corrupt.size()-1); bad(corrupt);
    corrupt=input; esnap_put32(corrupt.data()+20,1025); bad(corrupt);
    corrupt=input; esnap_put32(corrupt.data()+20,0); bad(corrupt);
    corrupt=input; corrupt[0]='O'; bad(corrupt); // Old OSN/other formats are rejected.
    Chunk cpu=find(input,"CPU "),rom=find(input,"ROM ");
    assert(cpu.size==40 && !memcmp(input.data()+cpu.data,"Z80 ",4));
    assert(esnap_u16(input.data()+cpu.data+4)==1 && esnap_u16(input.data()+cpu.data+6)==0);
    for(const char *architecture:{"8080","6502","68K "}) {
        corrupt=input; memcpy(corrupt.data()+cpu.data,architecture,4);
        chunk_crc(corrupt,"CPU "); bad(corrupt);
    }
    corrupt=input; esnap_put16(corrupt.data()+cpu.data+4,2); chunk_crc(corrupt,"CPU "); bad(corrupt);
    corrupt=input; esnap_put16(corrupt.data()+cpu.data+6,1); chunk_crc(corrupt,"CPU "); bad(corrupt);
    corrupt=input; esnap_put16(corrupt.data()+cpu.data+6,0x8000); chunk_crc(corrupt,"CPU "); bad(corrupt);
    // A valid legacy CPUZ/32-byte block must not restore machine state.
    corrupt=input; corrupt.erase(corrupt.begin()+cpu.data,corrupt.begin()+cpu.data+8);
    memcpy(corrupt.data()+cpu.header,"CPUZ",4);
    esnap_put32(corrupt.data()+cpu.header+12,32); esnap_put32(corrupt.data()+cpu.header+16,32);
    chunk_crc(corrupt,"CPUZ"); bad(corrupt);
    // A generic CPU block cannot omit its architecture envelope either.
    memcpy(corrupt.data()+cpu.header,"CPU ",4); file_crc(corrupt); bad(corrupt);
    corrupt=input; corrupt[cpu.data+8+26]=3; chunk_crc(corrupt,"CPU "); bad(corrupt);
    corrupt=input; corrupt[cpu.header+6]=2; file_crc(corrupt); bad(corrupt);
    corrupt=input; corrupt[cpu.header+8]=1; file_crc(corrupt); bad(corrupt);
    corrupt=input; corrupt[cpu.header+4]=1; file_crc(corrupt); bad(corrupt);
    corrupt=input; corrupt[cpu.data]^=1; file_crc(corrupt); bad(corrupt); // Per-block CRC independently checked.
    corrupt=input; esnap_put32(corrupt.data()+cpu.header+12,UINT32_MAX); file_crc(corrupt); bad(corrupt);
    corrupt=input; esnap_put32(corrupt.data()+cpu.header+16,39); file_crc(corrupt); bad(corrupt);
    Chunk sys=find(input,"SYS ");
    corrupt=input; corrupt[sys.data+4]='x'; chunk_crc(corrupt,"SYS "); bad(corrupt);
    corrupt=input; corrupt[sys.data+4+12]='x'; chunk_crc(corrupt,"SYS "); bad(corrupt);
    // Missing and duplicate known components; file CRC remains valid.
    corrupt=input; corrupt.erase(corrupt.begin()+cpu.header,corrupt.begin()+cpu.data+cpu.size);
    esnap_put32(corrupt.data()+20,esnap_u32(corrupt.data()+20)-1); file_crc(corrupt); bad(corrupt);
    corrupt=input; corrupt.insert(corrupt.end(),input.begin()+cpu.header,input.begin()+cpu.data+cpu.size);
    esnap_put32(corrupt.data()+20,esnap_u32(corrupt.data()+20)+1); file_crc(corrupt); bad(corrupt);
    read_budget=(int)input.size()+1024; unchanged_load("/ondra/esnaps/input.esnap"); read_budget=-1;
    corrupt=input; corrupt[rom.data]^=1; chunk_crc(corrupt,"ROM ");
    write_file(root+"/ondra/esnaps/different.esnap",corrupt);
    read_budget=(int)input.size()+65536+128; unchanged_load("/ondra/esnaps/different.esnap"); read_budget=-1;
    write_budget=1024; SD.remove("/ondra/esnaps/write-failure.esnap");
    assert(!ondra_snapshot_save("/ondra/esnaps/write-failure.esnap")); write_budget=-1;
    assert(!SD.exists("/ondra/esnaps/write-failure.esnap") && !SD.exists("/ondra/esnaps/write-failure.esnap.tmp"));
    tape_state=ONDRA_TAPE_PLAYING;
    assert(!ondra_snapshot_save("/ondra/esnaps/active-tape.esnap")); tape_state=ONDRA_TAPE_STOPPED;
    // Unknown optional blocks (arbitrary schema/encoding/instance) can be streamed past.
    corrupt=input; size_t extra=corrupt.size(); corrupt.resize(extra+24+513,0x73);
    uint8_t *header=corrupt.data()+extra; memset(header,0,24); memcpy(header,"NEW!",4);
    esnap_put16(header+4,17); esnap_put16(header+6,99); esnap_put16(header+8,42);
    esnap_put32(header+12,513); esnap_put32(header+16,513);
    esnap_put32(header+20,esnap_crc32(UINT32_MAX,header+24,513)^UINT32_MAX);
    esnap_put32(corrupt.data()+20,esnap_u32(corrupt.data()+20)+1); file_crc(corrupt);
    write_file(root+"/ondra/esnaps/optional.esnap",corrupt);
    assert(ondra_snapshot_load("/ondra/esnaps/optional.esnap")); check_state(input);
    esnap_put16(corrupt.data()+extra+10,ESNAP_REQUIRED); file_crc(corrupt); bad(corrupt);
    // Any component order, no metadata, and a future minor container version.
    corrupt.assign(input.begin(),input.begin()+32);
    auto list=chunks(input); unsigned count=0;
    for(auto it=list.rbegin();it!=list.rend();++it) {
        if(it->type=="META") continue;
        corrupt.insert(corrupt.end(),input.begin()+it->header,input.begin()+it->data+it->size); ++count;
    }
    esnap_put16(corrupt.data()+10,1); esnap_put32(corrupt.data()+20,count); file_crc(corrupt);
    write_file(root+"/ondra/esnaps/reordered.esnap",corrupt);
    assert(ondra_snapshot_load("/ondra/esnaps/reordered.esnap")); check_state(input);
    // Optional execution/PSG components may be absent; no old sound state
    // may reappear when the menu resumes audio after such a load.
    corrupt.assign(input.begin(),input.begin()+32); count=0;
    for(const auto &c:list) {
        if(c.type=="META" || c.type=="PSG " || c.type=="EXEC") continue;
        corrupt.insert(corrupt.end(),input.begin()+c.header,input.begin()+c.data+c.size); ++count;
    }
    esnap_put32(corrupt.data()+20,count); file_crc(corrupt);
    write_file(root+"/ondra/esnaps/minimal.esnap",corrupt);
    sn76489_audio_suspend(); assert(ondra_snapshot_load("/ondra/esnaps/minimal.esnap"));
    assert(!ondra_snapshot_paused()); sn76489_get_snapshot(&sound);
    assert(sound.registers[0]==0 && sound.registers[1]==15 && sound.write_count==0);
    sn76489_audio_resume(); sn76489_get_snapshot(&resumed);
    assert(!memcmp(&sound,&resumed,sizeof sound));
    assert(ondra_snapshot_load("/ondra/esnaps/input.esnap"));
    z80_snapshot_state_t cpu_state={}; z80_get_snapshot_state(&cpu_state);
    auto delayed=cpu_state; delayed.delayed_ei=1; delayed.delayed_di=1; delayed.cycle_counter=17;
    z80_set_snapshot_state(&delayed); SD.remove("/ondra/esnaps/delayed.esnap");
    assert(ondra_snapshot_save("/ondra/esnaps/delayed.esnap")); z80_set_snapshot_state(&cpu_state);
    assert(ondra_snapshot_load("/ondra/esnaps/delayed.esnap"));
    z80_snapshot_state_t restored={}; z80_get_snapshot_state(&restored);
    assert(!memcmp(&restored,&delayed,sizeof delayed));
    assert(ondra_snapshot_load("/ondra/esnaps/input.esnap"));
    for(unsigned k=0;k<120;++k) ondra_machine.run_frame();
    uint32_t after_run=ram_crc(); z80_get_snapshot_state(&cpu_state);
    uint64_t ticks,frames,ticks2,frames2; ondra_snapshot_get_time(&ticks,&frames);
    assert(ondra_snapshot_load("/ondra/esnaps/input.esnap"));
    for(unsigned k=0;k<120;++k) ondra_machine.run_frame();
    z80_get_snapshot_state(&restored); ondra_snapshot_get_time(&ticks2,&frames2);
    assert(after_run==ram_crc() && !memcmp(&cpu_state,&restored,sizeof cpu_state));
    assert(ticks==ticks2 && frames==frames2);
    assert(video_consume(&framebuffer[0][0],VGA_FB_W));
    char path[80]; assert(ondra_snapshot_save_new(path,sizeof path));
    assert(strstr(path,"/ondra/esnaps/ondra-") && strstr(path,".esnap"));
    assert(stopped>=2 && !suspended && audio_timer);
    printf("PASS: %s ESNAP, exact CPU/RAM/ROM/PSG Q32/time, 120-frame replay, required/optional blocks, order, CRCs, failed-load preservation and safe saves\n",argc>1?"webulator":"native");
}
