#include "ondra_test_support.h"
#include "machines/ondra/bin_files.h"

static uint32_t ram_crc() { return esnap_crc32(UINT32_MAX,ondra_ram(),65536); }
static void block(std::vector<uint8_t> &file,uint16_t addr,const std::vector<uint8_t> &bytes) {
    assert(bytes.size()<=65535);
    file.push_back(1); file.push_back(addr&255); file.push_back(addr>>8);
    file.push_back(bytes.size()&255); file.push_back(bytes.size()>>8);
    file.insert(file.end(),bytes.begin(),bytes.end());
}
static void start(std::vector<uint8_t> &file,uint16_t pc) {
    file.push_back(2); file.push_back(pc&255); file.push_back(pc>>8);
}
static bool load(const char *path) {
    sn76489_audio_suspend();
    bool ok=ondra_bin_file_load(path);
    sn76489_audio_resume();
    assert(!suspended); return ok;
}
static void unchanged_failure(const char *path,int budget=-1) {
    z80_snapshot_state_t cpu={},after={}; z80_get_snapshot_state(&cpu);
    ondra_bus_state_t bus={},later={}; ondra_bus_get_state(&bus);
    sn76489_snapshot_t sound={},next={}; sn76489_get_snapshot(&sound);
    uint64_t ticks,frames,ticks2,frames2; ondra_snapshot_get_time(&ticks,&frames);
    uint32_t ram=ram_crc(); unsigned stops=stopped;
    auto transport=tape_state;
    read_budget=budget; assert(!load(path)); read_budget=-1;
    z80_get_snapshot_state(&after); ondra_bus_get_state(&later); sn76489_get_snapshot(&next);
    ondra_snapshot_get_time(&ticks2,&frames2);
    assert(ram==ram_crc() && !memcmp(&cpu,&after,sizeof cpu));
    assert(!memcmp(&bus,&later,sizeof bus) && !memcmp(&sound,&next,sizeof sound));
    assert(ticks==ticks2 && frames==frames2 && stops==stopped && transport==tape_state);
    assert(*ondra_bin_file_last_error() && !ondra_bin_file_last_started());
}
static void bad(const std::vector<uint8_t> &bytes) {
    write_file(root+"/bad.bin",bytes); unchanged_failure("/bad.bin");
}
static void sequential(const char *profile,const std::vector<uint8_t> &a,const std::vector<uint8_t> &b,
                       const std::vector<uint8_t> &game_a,const std::vector<uint8_t> &game_b) {
    ondra_bus_init(a.data(),(int)a.size(),b.data(),(int)b.size());
    write_file(root+"/game-a.bin",game_a); write_file(root+"/game-b.bin",game_b);
    memset(ondra_ram(),0xA5,65536);
    assert(load("/game-a.bin")); uint32_t loaded=ram_crc();
    z80_snapshot_state_t first={},again={}; z80_get_snapshot_state(&first);
    ondra_bus_state_t bus={}; ondra_bus_get_state(&bus);
    uint64_t ticks,frames; ondra_snapshot_get_time(&ticks,&frames);
    assert(frames==50 && ticks>0 && bus.rows>0 && (bus.port03&1));
    for(unsigned f=0;f<120;++f) ondra_machine.run_frame();
    uint32_t running=ram_crc(); z80_snapshot_state_t run_cpu={}; z80_get_snapshot_state(&run_cpu);
    assert(load("/game-b.bin"));
    for(unsigned f=0;f<120;++f) ondra_machine.run_frame();
    // A warm reset keeps RAM, so start from the same contents: anything else
    // left over from game B must not reach game A.
    memset(ondra_ram(),0xA5,65536);
    assert(load("/game-a.bin")); z80_get_snapshot_state(&again);
    if(loaded!=ram_crc() || memcmp(&first,&again,sizeof first)) {
        fprintf(stderr,"%s: first RAM=%08X repeated RAM=%08X, IX=%04X/%04X IY=%04X/%04X I=%02X/%02X AFprime=%02X%02X/%02X%02X\n",profile,
                loaded,ram_crc(),first.registers.ix,again.registers.ix,first.registers.iy,again.registers.iy,
                first.registers.i,again.registers.i,first.registers.a_prime,first.registers.f_prime,
                again.registers.a_prime,again.registers.f_prime);
    }
    assert(loaded==ram_crc() && !memcmp(&first,&again,sizeof first));
    for(unsigned f=0;f<120;++f) ondra_machine.run_frame();
    z80_get_snapshot_state(&again);
    assert(running==ram_crc() && !memcmp(&run_cpu,&again,sizeof run_cpu));
    printf("PASS: %s sequential BIN A -> B -> A, initialized video, exact clean-load state and 120-frame replay\n",profile);
}
int main(int argc,char **argv) {
    root=".ondra-bin-test"; ::mkdir(root.c_str(),0700);
    sn76489_audio_init(7); assert(video_init(ondra_machine.video)); ondra_machine.boot();
    std::vector<uint8_t> executable;
    block(executable,0x4000,{0xC3,0x00,0x40}); block(executable,0xFFFF,{0x5A}); start(executable,0x4000);
    write_file(root+"/executable.bin",executable);
    memset(ondra_ram(),0xA5,65536);
    z80_state_t dirty={}; z80_get_state(&dirty); dirty.pc=0x1234; dirty.sp=0x1111; z80_set_state(&dirty);
    unsigned stops=stopped;
    assert(load("/executable.bin") && stopped==stops+1 && ondra_bin_file_last_started());
    assert(ondra_bin_file_last_start()==0x4000 && ondra_bin_file_last_blocks()==2);
    z80_state_t initialized={}; z80_get_state(&initialized);
    assert(initialized.pc==0x4000 && initialized.sp!=0x1111);
    assert(!memcmp(ondra_ram()+0x4000,"\xC3\x00\x40",3) && ondra_ram()[65535]==0x5A);
    assert(ondra_ram()[0x9000]==0xA5); // Warm reset: unwritten RAM survives, not the staging buffer.
    uint64_t ticks,frames; ondra_snapshot_get_time(&ticks,&frames); assert(frames==50);

    // Data-only files retain CPU, hardware, timing and active tape, including
    // short/overlapping blocks and the topmost address. Gaps remain untouched.
    std::vector<uint8_t> data;
    block(data,0x2000,{1,2,3,4}); block(data,0x2002,{9,8}); block(data,0xFFFF,{0xE1});
    write_file(root+"/data.bin",data);
    std::vector<uint8_t> expected(ondra_ram(),ondra_ram()+65536);
    expected[0x2000]=1; expected[0x2001]=2; expected[0x2002]=9; expected[0x2003]=8; expected[65535]=0xE1;
    z80_snapshot_state_t cpu={},after={}; z80_get_snapshot_state(&cpu);
    ondra_bus_state_t bus={},later={}; ondra_bus_get_state(&bus);
    sn76489_snapshot_t sound={},next={}; sn76489_get_snapshot(&sound);
    uint64_t ticks2,frames2; stops=stopped; tape_state=ONDRA_TAPE_PLAYING;
    assert(load("/data.bin") && !ondra_bin_file_last_started());
    z80_get_snapshot_state(&after); ondra_bus_get_state(&later); sn76489_get_snapshot(&next);
    ondra_snapshot_get_time(&ticks2,&frames2);
    assert(!memcmp(expected.data(),ondra_ram(),65536) && !memcmp(&cpu,&after,sizeof cpu));
    assert(!memcmp(&bus,&later,sizeof bus) && !memcmp(&sound,&next,sizeof sound));
    assert(stops==stopped && tape_state==ONDRA_TAPE_PLAYING && ticks==ticks2 && frames==frames2);

    // Stage errors must preserve the entire machine, even after good blocks.
    bad({}); bad({0xFF}); bad({1,0}); bad({1,0xFF,0xFF,2,0,1,2}); bad({1,0,0,10,0,1}); bad({2,0});
    auto broken=data; broken.push_back(0xFF); bad(broken);
    unchanged_failure("/missing.bin");
    for(int budget:{0,1,4,5,6,7,8,9,10,11,12,(int)executable.size()-1})
        unchanged_failure("/executable.bin",budget);
    tape_state=ONDRA_TAPE_STOPPED;

    // The format can describe all 64 KB, or more than framebuffer capacity
    // on disk through repeated overlapping blocks. Neither needs extra RAM.
    std::vector<uint8_t> full;
    block(full,0,std::vector<uint8_t>(65535,0x6D)); block(full,0xFFFF,{0x6D});
    write_file(root+"/full.bin",full); assert(load("/full.bin"));
    for(unsigned i=0;i<65536;++i) assert(ondra_ram()[i]==0x6D);
    std::vector<uint8_t> large;
    for(uint8_t value:{1,2,3}) block(large,0x1000,std::vector<uint8_t>(40000,value));
    assert(large.size()>VGA_FB_W*VGA_FB_H);
    write_file(root+"/large.bin",large); assert(load("/large.bin"));
    for(unsigned i=0;i<65536;++i) assert(ondra_ram()[i]==(i>=0x1000 && i<0x1000+40000 ? 3 : 0x6D));
    assert(ondra_bin_file_last_blocks()==3);
    puts("PASS: BIN reset/warm-up, data-only preservation, sparse/overlapping/full RAM, large files, short I/O and failed-load preservation");
    if(argc>1) {
        const std::string reference=argv[1];
        auto game_a=read_file(reference+"/bins/Stechovicky_poklad.bin");
        auto game_b=read_file(reference+"/bins/Ondra_mezi_balvany_OndraSD.bin");
        for(const char *profile:{"Ondra_TESLA_V5","Ondra_ViLi_v25","Ondra_ViLi_v27","Ondra_BASICEXP_V5","Ondra_PLUS"}) {
            auto a=read_file(reference+"/roms/"+profile+"_a.rom");
            auto b=read_file(reference+"/roms/"+profile+"_b.rom");
            sequential(profile,a,b,game_a,game_b);
        }
    }
}
