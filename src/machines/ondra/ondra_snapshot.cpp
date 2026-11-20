#include "ondra_snapshot.h"
#include <SD.h>
#include <stdio.h>
#include <string.h>
#include "sd_files.h"
#include "cart_flash.h"
#include "usb_keyboard_host.h"
#include "usb_keyboard_input.h"
#include "vga.h"
#include "tape_files.h"

static char last_error[96];
static int loaded_paused;
static const char cache_name[] = "Ondra ESNAP ROM";
static const char meta[] = "{\"format\":\"ESNAP\",\"machineId\":\"ondra-spo186\",\"variant\":\"default\","
                           "\"emulator\":{\"id\":\"picoM8\",\"snapshotSchema\":1}}";
static int error(const char *text) {
    sd_copy_name(last_error, sizeof last_error, text); return 0;
}
const char *ondra_snapshot_error(void) { return last_error; }
int ondra_snapshot_paused(void) { return loaded_paused; }

/* Mandatory machine components first, followed by optional components.
   The on-disk order is unrestricted; these indices only track duplicates. */
static const char types[][5] = {"SYS ","TIME","CPU ","MACH","RAM ","ROM ","PSG ","EXEC","META"};
static const uint32_t lengths[] = {23,16,40,8,65536,16384,48,1,0};
struct snapshot_info {
    ondra_snapshot_state_t state;
    uint32_t ram_offset, rom_offset, ram_crc, rom_crc;
};
static int component(const uint8_t *header) {
    if (esnap_u16(header+4)) return -1;
    for (unsigned k=0; k<sizeof types/sizeof types[0]; ++k)
        if (!memcmp(header,types[k],4)) return (int)k;
    return -1;
}
static int validate(File &file, snapshot_info *info) {
    uint8_t header[ESNAP_HEADER_SIZE], chunk[ESNAP_CHUNK_HEADER_SIZE], block[256];
    if (!file || !file.seek(0) || !sd_read_exact(file,header,sizeof header))
        return error("Cannot read ESNAP header");
    if (memcmp(header,"EMUSNAP\0",8) || esnap_u16(header+8)!=1 ||
        esnap_u16(header+12)!=ESNAP_HEADER_SIZE || esnap_u16(header+14)!=ESNAP_CHUNK_HEADER_SIZE)
        return error("Unsupported ESNAP format/version");
    const uint32_t size=file.size(), count=esnap_u32(header+20);
    if (size!=esnap_u32(header+24) || !count || count>ESNAP_MAX_CHUNKS)
        return error("Invalid ESNAP size/block count");
    uint32_t offset=sizeof header, crc=UINT32_MAX, seen=0;
    for (uint32_t index=0; index<count; ++index) {
        if (size-offset<sizeof chunk || !sd_read_exact(file,chunk,sizeof chunk))
            return error("Incomplete ESNAP block header");
        crc=esnap_crc32(crc,chunk,sizeof chunk); offset+=sizeof chunk;
        const uint32_t length=esnap_u32(chunk+12), expected=esnap_u32(chunk+20);
        if (length!=esnap_u32(chunk+16) || length>size-offset)
            return error("Invalid ESNAP block size/compression");
        int kind=component(chunk);
        const bool required=esnap_u16(chunk+10)&ESNAP_REQUIRED;
        if (kind<0 && required) return error("Unknown required ESNAP component");
        if (kind>=0) {
            if (seen&(1u<<kind)) return error("Duplicate ESNAP component");
            seen|=1u<<kind;
            if (kind==8) {
                // Optional metadata may be ignored without a JSON parser.
                if (required) return error("Required ESNAP metadata is unsupported");
            } else if (esnap_u16(chunk+6)!=1 || esnap_u16(chunk+8)!=ESNAP_RAW || length!=lengths[kind])
                return error("Unsupported ESNAP component schema/size");
        }
        uint32_t data_crc=UINT32_MAX;
        for (uint32_t read=0; read<length;) {
            size_t part=length-read < sizeof block ? length-read : sizeof block;
            if (!sd_read_exact(file,block,part)) return error("Cannot read ESNAP data");
            crc=esnap_crc32(crc,block,part); data_crc=esnap_crc32(data_crc,block,part);
            read+=(uint32_t)part;
        }
        data_crc^=UINT32_MAX;
        if (data_crc!=expected) return error("ESNAP block CRC32 mismatch");
        if (kind==4) { info->ram_offset=offset; info->ram_crc=data_crc; }
        else if (kind==5) { info->rom_offset=offset; info->rom_crc=data_crc; }
        else if (kind>=0 && kind<8 && !ondra_esnap_decode(types[kind],block,length,&info->state))
            return error(kind==0 ? "Unsupported ESNAP machine/variant" : "Invalid ESNAP component state");
        offset+=length;
    }
    if ((seen&63u)!=63u) return error("Missing required ESNAP component");
    if (offset!=size || (crc^UINT32_MAX)!=esnap_u32(header+28))
        return error("ESNAP length/file CRC32 mismatch");
    return 1;
}
static void service_usb(void *) { usb_keyboard_host_task(); }
static int rom_reader(void *ctx, uint8_t *dst, size_t len) {
    return sd_read_exact(*(File *)ctx,dst,len) ? (int)len : 0;
}
int ondra_snapshot_load(const char *path) {
    last_error[0]=0;
    if (!sd_card_init()) return error(sd_card_last_error());
    File file=SD.open(path,FILE_READ);
    snapshot_info info={};
    if (!validate(file,&info)) return 0;
    // Stage RAM in the paused logical framebuffer and ROM in an inactive
    // flash slot. No read/checksum failure may change the running machine.
    vga_suspend();
    uint8_t *staged_ram=&vga_framebuffer()[0][0];
    int ok=file.seek(info.ram_offset);
    uint32_t crc=UINT32_MAX;
    for (uint32_t offset=0; ok && offset<65536; offset+=256) {
        ok=sd_read_exact(file,staged_ram+offset,256);
        if (ok) crc=esnap_crc32(crc,staged_ram+offset,256);
    }
    if (!ok || (crc^UINT32_MAX)!=info.ram_crc) {
        vga_clear(0); vga_resume(); return error("ESNAP RAM could not be staged");
    }
    cart_flash_slot_t slot=ondra_bus_rom_pointer()==cart_flash_slot_data(CART_FLASH_SLOT_SYSTEM)
                          ? CART_FLASH_SLOT_CART : CART_FLASH_SLOT_SYSTEM;
    if (!cart_flash_slot_matches(slot,CART_FLASH_SYSTEM_ONDRA,cache_name,16384,info.rom_crc)) {
        ok=file.seek(info.rom_offset) &&
           cart_flash_slot_store(slot,CART_FLASH_SYSTEM_ONDRA,cache_name,16384,
                                 info.rom_crc,rom_reader,&file,service_usb,NULL);
    }
    const uint8_t *rom=cart_flash_slot_data(slot);
    if (!ok || !rom || (esnap_crc32(UINT32_MAX,rom,16384)^UINT32_MAX)!=info.rom_crc) {
        vga_clear(0); vga_resume(); return error("ESNAP ROM could not be staged");
    }
    file.close();
    ondra_tape_file_stop();
    sn76489_reset();
    memcpy(ondra_ram(),staged_ram,65536);
    ondra_bus_set_state(&info.state.bus,rom);
    if (info.state.has_psg) sn76489_set_snapshot(&info.state.psg);
    z80_set_snapshot_state(&info.state.cpu);
    ondra_snapshot_set_time(info.state.master_tstates,info.state.total_frames);
    usb_keyboard_input_clear_report();
    loaded_paused=info.state.paused;
    vga_clear(0); vga_resume();
    return 1;
}
static int write_exact(File &file, const uint8_t *data, size_t len) {
    while (len) {
        size_t got=file.write(data,len);
        if (!got || got>len) return 0;
        data+=got; len-=got; usb_keyboard_host_task();
    }
    return 1;
}
static void payload(unsigned kind, uint32_t offset, uint8_t *block, size_t len,
                    const uint8_t *small) {
    if (kind==4) memcpy(block,ondra_ram()+offset,len);
    else if (kind==5) ondra_bus_read_rom(offset,block,len);
    else memcpy(block,small+offset,len);
}
int ondra_snapshot_save(const char *path) {
    last_error[0]=0;
    if (!sd_card_init()) return error(sd_card_last_error());
    ondra_tape_state_t tape=ondra_tape_file_state();
    if (tape==ONDRA_TAPE_ARMED || tape==ONDRA_TAPE_PLAYING || tape==ONDRA_TAPE_RECORDING)
        return error("Stop tape before saving (ESNAP 1.0)");
    if (SD.exists(path)) return error("Snapshot already exists");
    if ((!SD.exists("/ondra") && !SD.mkdir("/ondra")) ||
        (!SD.exists(ONDRA_SNAPSHOT_DIR) && !SD.mkdir(ONDRA_SNAPSHOT_DIR)))
        return error("Cannot create snapshot folder");
    ondra_snapshot_state_t state={};
    z80_get_snapshot_state(&state.cpu); ondra_bus_get_state(&state.bus);
    sn76489_get_snapshot(&state.psg); state.has_psg=1;
    ondra_snapshot_get_time(&state.master_tstates,&state.total_frames);
    char temporary[SD_FILE_PATH_MAX];
    if (snprintf(temporary,sizeof temporary,"%s.tmp",path)>=(int)sizeof temporary)
        return error("Snapshot path is too long");
    if (SD.exists(temporary) && !SD.remove(temporary)) return error("Cannot replace temporary snapshot");
    File file=SD.open(temporary,FILE_WRITE);
    uint8_t header[ESNAP_HEADER_SIZE]={0}, chunk[ESNAP_CHUNK_HEADER_SIZE], block[256], small[48];
    int ok=file && write_exact(file,header,sizeof header);
    uint32_t crc=UINT32_MAX, size=sizeof header;
    const unsigned count=sizeof types/sizeof types[0];
    for (unsigned kind=0; ok && kind<count; ++kind) {
        const uint8_t *data=small;
        uint32_t length=lengths[kind];
        if (kind==8) { data=(const uint8_t *)meta; length=sizeof meta-1; }
        else if (kind!=4 && kind!=5) length=(uint32_t)ondra_esnap_encode(types[kind],small,&state);
        uint32_t data_crc=UINT32_MAX;
        for (uint32_t offset=0; offset<length;) {
            size_t part=length-offset<sizeof block ? length-offset : sizeof block;
            payload(kind,offset,block,part,data); data_crc=esnap_crc32(data_crc,block,part);
            offset+=(uint32_t)part;
        }
        memset(chunk,0,sizeof chunk); memcpy(chunk,types[kind],4);
        esnap_put16(chunk+6,1); esnap_put16(chunk+8,kind==8?ESNAP_JSON:ESNAP_RAW);
        esnap_put16(chunk+10,(kind<6?ESNAP_REQUIRED:0) | (kind==5?ESNAP_MEDIA:0));
        esnap_put32(chunk+12,length); esnap_put32(chunk+16,length);
        esnap_put32(chunk+20,data_crc^UINT32_MAX);
        ok=write_exact(file,chunk,sizeof chunk); crc=esnap_crc32(crc,chunk,sizeof chunk);
        for (uint32_t offset=0; ok && offset<length;) {
            size_t part=length-offset<sizeof block ? length-offset : sizeof block;
            payload(kind,offset,block,part,data); crc=esnap_crc32(crc,block,part);
            ok=write_exact(file,block,part); offset+=(uint32_t)part;
        }
        size+=(uint32_t)sizeof chunk+length;
    }
    memcpy(header,"EMUSNAP\0",8); esnap_put16(header+8,1);
    esnap_put16(header+12,sizeof header); esnap_put16(header+14,sizeof chunk);
    esnap_put32(header+20,count); esnap_put32(header+24,size); esnap_put32(header+28,crc^UINT32_MAX);
    if (ok) ok=file.seek(0) && write_exact(file,header,sizeof header);
    file.flush(); file.close();
    if (ok) {
        File check=SD.open(temporary,FILE_READ); snapshot_info verified={};
        ok=validate(check,&verified); check.close();
    }
    if (ok) ok=!SD.exists(path) && SD.rename(temporary,path);
    if (!ok) { SD.remove(temporary); return error("ESNAP write/verification failed"); }
    return 1;
}
int ondra_snapshot_save_new(char *path, size_t size) {
    if (!sd_card_init()) return error(sd_card_last_error());
    for (unsigned index=1; index<=9999; ++index) {
        if (snprintf(path,size,ONDRA_SNAPSHOT_DIR "/ondra-%04u.esnap",index)>=(int)size)
            return error("Snapshot path is too long");
        if (!SD.exists(path)) return ondra_snapshot_save(path);
        usb_keyboard_host_task();
    }
    return error("No free snapshot filename");
}
