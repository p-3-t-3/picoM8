#include "machines/ondra/ondra.h"
#include "machines/ondra/builtin_roms.h"
#include "machines/ondra/bin_files.h"
#include "machines/ondra/tape_files.h"
#include "machines/ondra/ondra_snapshot.h"
#include "platform/menu.h"
#include "platform/sd_files.h"
#include "platform/fb_draw.h"
#include "platform/vga.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sd_file_entry_t entries[2];
static const char *names[]={"alpha.esnap","beta.esnap"};
static int files,held,choices[4],choice_count,choice_at,saves,loads,messages;
static int save_ok,load_ok,paused,invalid;
static char loaded_path[SD_FILE_PATH_MAX];
int sd_file_browser_scan(const char *dir,const char *ext) {
    assert(!held && !strcmp(dir,"/ondra/esnaps") && !strcmp(ext,"esnap"));
    held=1;
    for(int i=0;i<files;++i) {
        snprintf(entries[i].name,sizeof entries[i].name,"%s",names[i]);
        snprintf(entries[i].path,sizeof entries[i].path,"%s/%s",dir,names[i]);
        entries[i].flags=invalid;
    }
    return files!=0; // A missing/empty folder must still allow saving.
}
int sd_file_browser_count(void) { assert(held); return files; }
const sd_file_entry_t *sd_file_browser_get(int index) {
    assert(held && index>=0 && index<files); return entries+index;
}
void sd_file_browser_release(void) {
    assert(held); held=0; memset(entries,0xDD,sizeof entries);
}
int sd_file_entry_usable(const sd_file_entry_t *entry) { return entry && !entry->flags; }
const char *sd_file_entry_error(const sd_file_entry_t *entry) { (void)entry; return "Long path"; }
const char *sd_base_name(const char *path) {
    const char *p=strrchr(path,'/'); return p?p+1:path;
}
int menu_select_list(const char *title,const char *unit,int count,int selected,
                     menu_row_fn row,void *ctx,unsigned flags) {
    assert(!strcmp(title,"Snapshot - Ondra") && !strcmp(unit,"Stav"));
    assert(flags&MENU_FLAG_CANCEL); assert(count==files+1 && selected>=0);
    char line[128]; row(0,line,sizeof line,ctx); assert(!strcmp(line,"Uložit snapshot"));
    for(int i=0;i<files;++i) { row(i+1,line,sizeof line,ctx); assert(!strcmp(line,names[i])); }
    assert(choice_at<choice_count);
    int choice=choices[choice_at++]; assert(choice<count); return choice;
}
void menu_notice(const char *headline,const char *detail) { assert(headline && detail && !held); }
void menu_message(const char *headline,const char *detail) { assert(headline && detail); ++messages; }
int ondra_snapshot_save_new(char *path,size_t size) {
    assert(!held); ++saves;
    if(save_ok) { files=1; snprintf(path,size,"/ondra/esnaps/alpha.esnap"); }
    return save_ok;
}
int ondra_snapshot_load(const char *path) {
    assert(!held); ++loads; snprintf(loaded_path,sizeof loaded_path,"%s",path); return load_ok;
}
const char *ondra_snapshot_error(void) { return "Test failure"; }
int ondra_snapshot_paused(void) { return paused; }

/* Other menu actions are linked but must never run in these scenarios. */
#define UNUSED(type,name,args,result) type name args { assert(!"Unexpected action: " #name); return result; }
#define UNUSED_VOID(name,args) void name args { assert(!"Unexpected action: " #name); }
UNUSED_VOID(ondra_bin_files_init,(void))
UNUSED_VOID(ondra_bin_files_release,(void))
UNUSED(int,ondra_bin_file_count,(void),0)
UNUSED(const char *,ondra_bin_file_name,(int i),"")
UNUSED(const char *,ondra_bin_file_path,(int i),"")
UNUSED(uint32_t,ondra_bin_file_size,(int i),0)
UNUSED(int,ondra_bin_file_load,(const char *p),0)
UNUSED(const char *,ondra_bin_file_last_error,(void),"")
UNUSED_VOID(ondra_rom_profiles_init,(void))
UNUSED(int,ondra_rom_profile_count,(void),0)
UNUSED(int,ondra_rom_default_profile,(void),0)
UNUSED(const ondra_rom_profile_t *,ondra_rom_profile_get,(int i),NULL)
UNUSED(int,ondra_rom_profile_prepare,(int i),0)
UNUSED(const char *,ondra_rom_profile_last_error,(void),"")
UNUSED_VOID(ondra_tape_files_init,(void))
UNUSED_VOID(ondra_tape_files_release,(void))
UNUSED(int,ondra_tape_file_count,(void),0)
UNUSED(const char *,ondra_tape_file_name,(int i),"")
UNUSED(const char *,ondra_tape_file_path,(int i),"")
UNUSED(uint32_t,ondra_tape_file_size,(int i),0)
UNUSED(int,ondra_tape_file_validate,(int i),0)
UNUSED(int,ondra_tape_file_play,(int i),0)
UNUSED_VOID(ondra_tape_file_stop,(void))
UNUSED(ondra_tape_state_t,ondra_tape_file_state,(void),ONDRA_TAPE_STOPPED)
UNUSED(int,ondra_tape_file_progress_percent,(void),0)
UNUSED(const char *,ondra_tape_file_last_error,(void),"")
UNUSED_VOID(ondra_bus_init,(const uint8_t *a,int al,const uint8_t *b,int bl))
UNUSED(int,ondra_monitor_color_get,(void),0)
UNUSED_VOID(ondra_monitor_color_set,(int i))
UNUSED(const char *,ondra_monitor_color_name,(int i),"")
UNUSED_VOID(ondra_snapshot_set_time,(uint64_t t,uint64_t f))
UNUSED(int,sd_name_compare,(const char *a,const char *b),0)
UNUSED_VOID(menu_set_subtitle,(const char *p))
UNUSED_VOID(fb_draw_begin,(void))
UNUSED_VOID(fb_fill_rect,(int x,int y,int w,int h,uint8_t c))
UNUSED_VOID(fb_draw_text,(int x,int y,const char *p,uint8_t fg,uint8_t bg,int scale,int opaque))
UNUSED(int,fb_text_width,(const char *p,int scale),0)
UNUSED_VOID(vga_resync,(void))
UNUSED(uint64_t,time_us_64,(void),0)

static void scenario(int count,int first,int second) {
    assert(!held); files=count; choices[0]=first; choices[1]=second;
    choice_count=second==-2?1:2; choice_at=saves=loads=messages=invalid=paused=0;
    save_ok=load_ok=1; loaded_path[0]=0;
}
int main(void) {
    const char *labels[]={"EPROM","BIN","Použít změny","Kazeta","Snapshot","Obraz","NMI"};
    assert(ondra_menu.count==7 && ondra_menu.scanlines_before==6 && ondra_menu.reset_before==0);
    for(int i=0;i<7;++i) assert(!strcmp(ondra_menu.items[i].label,labels[i]));
    assert(!strcmp(ondra_menu.items[4].detail(),"Uložit / načíst stav"));
    scenario(0,-1,-2);
    assert(ondra_menu.select(4)==MACHINE_MENU_STAY && !held && !saves && !loads);
    scenario(0,0,1); // Save in an empty folder, refresh, load the newly saved file.
    assert(ondra_menu.select(4)==MACHINE_MENU_RESUME);
    assert(saves==1 && loads==1 && messages==1 && !strcmp(loaded_path,"/ondra/esnaps/alpha.esnap"));
    scenario(2,2,-2); // File row 2 means the second file, not the first.
    assert(ondra_menu.select(4)==MACHINE_MENU_RESUME && loads==1);
    assert(!strcmp(loaded_path,"/ondra/esnaps/beta.esnap"));
    scenario(2,1,-2); paused=1;
    assert(ondra_menu.select(4)==MACHINE_MENU_STAY && loads==1 && !held);
    scenario(2,2,-1); load_ok=0;
    assert(ondra_menu.select(4)==MACHINE_MENU_STAY && loads==1 && messages==1 && !held);
    scenario(0,0,-1); save_ok=0;
    assert(ondra_menu.select(4)==MACHINE_MENU_STAY && saves==1 && messages==1 && !held);
    scenario(2,1,-1); invalid=1;
    assert(ondra_menu.select(4)==MACHINE_MENU_STAY && !loads && messages==1 && !held);
    puts("PASS: real Ondra menu ordering, snapshot Save-first list, empty folder, refresh, file offsets, cancellation, paused loads and errors");
}
