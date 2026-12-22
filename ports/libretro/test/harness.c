// Mini frontend pro test picom8_libretro.so: dlopen, běh snímků, PPM, zvuk.
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "libretro.h"

#define SYM(n) n##_t n
typedef void (*fv)(void);
static void *h;
#define L(n) ((void)0)
static unsigned (*api_version)(void);
static void (*set_env)(retro_environment_t);
static void (*set_video)(retro_video_refresh_t);
static void (*set_audio)(retro_audio_sample_t);
static void (*set_batch)(retro_audio_sample_batch_t);
static void (*set_poll)(retro_input_poll_t);
static void (*set_state)(retro_input_state_t);
static void (*r_init)(void);
static bool (*r_load)(const struct retro_game_info*);
static void (*r_run)(void);
static void (*r_avinfo)(struct retro_system_av_info*);
static size_t (*r_ssize)(void);
static bool (*r_ser)(void*,size_t);
static bool (*r_unser)(const void*,size_t);
static void *(*r_mem)(unsigned);
static void (*r_reset)(void);

static const uint16_t *last_fb; static unsigned fw, fh, fpitch;
static size_t audio_frames_total; static int audio_calls; static long audio_abs_sum; static int16_t amax;
static unsigned pad;          // bitmaska RETRO_DEVICE_ID_JOYPAD_*
static int key_down[RETROK_LAST];
static const char *opt_dpad = "both";
static const char *opt_eprom = NULL;
static const char *opt_es = "off";
static const char *opt_sord_video = "pal", *opt_sord_border = "off";
static const char *opt_btn_x = NULL;
static int opt_updated;

static void lg(enum retro_log_level l, const char *f, ...) { va_list a; va_start(a,f); vprintf(f,a); va_end(a); }
static bool env(unsigned cmd, void *d) {
  switch (cmd) {
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback*)d)->log = lg; return true;
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *(enum retro_pixel_format*)d == RETRO_PIXEL_FORMAT_RGB565;
  case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned*)d = 1; return true;
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS: {
      const struct retro_core_option_definition *o = d;
      for (; o->key; ++o) {
          printf("  option %s (%s) default=%s:", o->key, o->desc, o->default_value);
          for (int i = 0; o->values[i].value; ++i) printf(" [%s]", o->values[i].value);
          printf("\n");
      }
      return true; }
  case RETRO_ENVIRONMENT_GET_VARIABLE: {
      struct retro_variable *v = d;
      if (!strcmp(v->key, "picom8_ondra_dpad")) { v->value = opt_dpad; return true; }
      if (!strcmp(v->key, "picom8_ondra_monitor")) { v->value = "amber"; return true; }
      if (!strcmp(v->key, "picom8_sordm5_video")) { v->value = getenv("SVIDEO") ? getenv("SVIDEO") : opt_sord_video; return true; }
      if (!strcmp(v->key, "picom8_sordm5_border")) { v->value = getenv("SBORDER") ? getenv("SBORDER") : opt_sord_border; return true; }
      if (!strcmp(v->key, "picom8_sordm5_btn_x") && opt_btn_x) { v->value = opt_btn_x; return true; }
      if (!strcmp(v->key, "picom8_ondra_install_es")) { v->value = opt_es; return true; }
      if (!strcmp(v->key, "picom8_ondra_btn_x") && opt_btn_x) { v->value = opt_btn_x; return true; }
      if (!strcmp(v->key, "picom8_ondra_eprom") && (opt_eprom || getenv("EPROM"))) { v->value = opt_eprom ? opt_eprom : getenv("EPROM"); return true; }
      return false; }
  case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)d = opt_updated; opt_updated = 0; return true;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char**)d = getenv("SYSDIR") ? getenv("SYSDIR") : "./system"; return true;
  case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME: return true;
  case RETRO_ENVIRONMENT_GET_LIBRETRO_PATH: *(const char**)d = "/tmp/cores/picom8v07_libretro.so"; return true;
  case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: return true;
  case RETRO_ENVIRONMENT_SET_MESSAGE: printf("  MSG: %s\n", ((struct retro_message*)d)->msg); return true;
  default: return false;
  }
}
static void video(const void *data, unsigned w, unsigned hh, size_t pitch) { if (data) last_fb = data; fw=w; fh=hh; fpitch=pitch; }
static void asample(int16_t l, int16_t r) {}
static size_t abatch(const int16_t *d, size_t n) { audio_frames_total += n; audio_calls++;
  for (size_t i=0;i<n*2;i++){ int v=d[i]<0?-d[i]:d[i]; audio_abs_sum+=v; if (v>amax) amax=v;} return n; }
static void poll(void) {}
static int16_t istate(unsigned port, unsigned dev, unsigned idx, unsigned id) {
  if (port) return 0;
  if (dev == RETRO_DEVICE_JOYPAD) return (pad >> id) & 1;
  if (dev == RETRO_DEVICE_KEYBOARD) return id < RETROK_LAST ? key_down[id] : 0;
  return 0;
}
static void ppm(const char *name) {
  FILE *f = fopen(name, "wb"); fprintf(f, "P6 %u %u 255\n", fw, fh);
  for (unsigned y=0;y<fh;y++) for (unsigned x=0;x<fw;x++) {
    uint16_t p = last_fb[y*(fpitch/2)+x];
    unsigned char c[3] = { (p>>11)<<3, ((p>>5)&63)<<2, (p&31)<<3 }; fwrite(c,1,3,f); }
  fclose(f);
}
static unsigned long fbhash(void){ unsigned long hsh=1469598103UL; for(unsigned i=0;i<fh*fpitch/2;i++){hsh^=last_fb[i];hsh*=1099511628211UL;} return hsh;}
static void run(int n){ for(int i=0;i<n;i++) r_run(); }

int main(int argc, char **argv) {
  h = dlopen(getenv("CORE") ? getenv("CORE") : "./picom8_libretro.so", RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
#define G(v,n) *(void**)&v = dlsym(h, n); if(!v){printf("missing %s\n",n);return 1;}
  G(api_version,"retro_api_version"); G(set_env,"retro_set_environment"); G(set_video,"retro_set_video_refresh");
  G(set_audio,"retro_set_audio_sample"); G(set_batch,"retro_set_audio_sample_batch"); G(set_poll,"retro_set_input_poll");
  G(set_state,"retro_set_input_state"); G(r_init,"retro_init"); G(r_load,"retro_load_game"); G(r_run,"retro_run");
  G(r_avinfo,"retro_get_system_av_info"); G(r_ssize,"retro_serialize_size"); G(r_ser,"retro_serialize");
  G(r_unser,"retro_unserialize"); G(r_mem,"retro_get_memory_data"); G(r_reset,"retro_reset");
  const char *mode = argc > 1 ? argv[1] : "nogame";
  const char *content = argc > 2 ? argv[2] : NULL;
  if (argc > 3) opt_dpad = argv[3];
  set_env(env); set_video(video); set_audio(asample); set_batch(abatch); set_poll(poll); set_state(istate);
  r_init();
  struct retro_game_info gi = { content, NULL, 0, NULL };
  if (!r_load(content ? &gi : NULL)) { puts("LOAD FAILED"); return 2; }
  struct retro_system_av_info av; r_avinfo(&av);
  printf("av %ux%u fps=%.4f rate=%.0f aspect=%.3f\n", av.geometry.base_width, av.geometry.base_height, av.timing.fps, av.timing.sample_rate, av.geometry.aspect_ratio);
  uint8_t *ram = r_mem(RETRO_MEMORY_SYSTEM_RAM);

  if (!strcmp(mode,"nogame")) {
    audio_frames_total=0; audio_calls=0; run(200);
    printf("audio: %zu frames in %d calls (%.2f per frame)\n", audio_frames_total, audio_calls, (double)audio_frames_total/audio_calls);
    ppm("nogame.ppm");
  } else if (!strcmp(mode,"bin")) {
    run(30); ppm("bin.ppm");
    printf("idle  row9=%02X row7=%02X\n", ram[0x9000], ram[0x9001]);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_UP; run(3);
    printf("UP    row9=%02X row7=%02X\n", ram[0x9000], ram[0x9001]);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(3);
    printf("A     row9=%02X row7=%02X\n", ram[0x9000], ram[0x9001]);
    pad = 0; key_down[RETROK_KP8]=1; run(3);
    printf("KP8   row9=%02X row7=%02X\n", ram[0x9000], ram[0x9001]);
    key_down[RETROK_KP8]=0; run(3);
    printf("idle  row9=%02X row7=%02X\n", ram[0x9000], ram[0x9001]);
  } else if (!strcmp(mode,"state")) {
    run(30);
    size_t sz = r_ssize(); void *st = malloc(sz); printf("state size %zu ok=%d\n", sz, r_ser(st, sz));
    run(120); unsigned long h1 = fbhash(); uint8_t *r1 = malloc(65536); memcpy(r1, ram, 65536);
    printf("unser ok=%d\n", r_unser(st, sz));
    run(120); unsigned long h2 = fbhash();
    printf("determinism: fb %s, ram %s\n", h1==h2?"SHODA":"ROZDIL", memcmp(r1,ram,65536)?"ROZDIL":"SHODA");
  } else if (!strcmp(mode,"sound")) {
    run(10); audio_frames_total=0; audio_abs_sum=0; amax=0; run(50);
    printf("sound: frames=%zu avg|x|=%ld max=%d\n", audio_frames_total, audio_abs_sum/(long)(audio_frames_total*2), amax);
  } else if (!strcmp(mode,"fresh") || !strcmp(mode,"reload")) {
    /* Nahrání z menu do běžícího stroje musí dát stejný stroj jako čerstvé
       spuštění: reload = hra A, pak z menu druhá položka adresáře. */
    if (!strcmp(mode,"reload")) {
      run(60);
      pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2);
      pad = 1u<<RETRO_DEVICE_ID_JOYPAD_DOWN; run(1); pad = 0; run(1);
      pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0;
    }
    run(60);
    unsigned long hr = 1469598103UL;
    for (int i = 0; i < 65536; i++) { hr ^= ram[i]; hr *= 1099511628211UL; }
    printf("%s: RAM %016lx FB %016lx\n", mode, hr, fbhash());
  } else if (!strcmp(mode,"data")) {
    /* BIN bez start bloku (3. položka) do běžícího programu: bez resetu. */
    run(60); ram[0x9000] = 0x11;
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2);
    for (int i = 0; i < 2; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_DOWN; run(1); pad = 0; run(1); }
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(5);
    printf("data: 9100=%02X (cekam 5A), 9000=%02X (program bezi), 8000=%02X (program v RAM: F3)\n",
           ram[0x9100], ram[0x9000], ram[0x8000]);
  } else if (!strcmp(mode,"keys")) {
    /* matice: program kopíruje E000..E009 do 9000..9009 */
    opt_btn_x = argc > 3 ? argv[3] : "5"; opt_updated = 1;
    run(60);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_X; run(8);
    printf("X=%s rows:", opt_btn_x); for (int i=0;i<10;i++) printf(" %02X", ram[0x9000+i]); printf("\n");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(3);
    printf("A    rows:"); for (int i=0;i<10;i++) printf(" %02X", ram[0x9000+i]); printf("\n");
    pad = 0; run(8);
    printf("klid rows:"); for (int i=0;i<10;i++) printf(" %02X", ram[0x9000+i]); printf("\n");
  } else if (!strcmp(mode,"es")) {
    run(5);
    const char *seq[] = { "install", "off", "install", "uninstall", "install" };
    for (int k = 0; k < 5; k++) { opt_es = seq[k]; opt_updated = 1; run(2); printf("== %s\n", seq[k]); }
  } else if (!strcmp(mode,"keysmenu")) {
    /* Select -> nahoru na „Tlačítka pro tuto hru“ (2× nahoru z hry), A,
       dolů na X (2×), vpravo dokud nebude 5 (5 = index 21 -> z none 21×
       vpravo), B = uložit. Pak test X v matici. */
    run(30);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2);
    for (int i = 0; i < 2; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_UP; run(1); pad = 0; run(1); }
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2);
    for (int i = 0; i < 2; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_DOWN; run(1); pad = 0; run(1); }
    for (int i = 0; i < 21; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT; run(1); pad = 0; run(1); }
    ppm("keys1.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2);
    ppm("keys2.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_B; run(1); pad = 0; run(30);   /* zavřít menu */
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_X; run(8);
    printf("X po ulozeni rows:"); for (int i=0;i<10;i++) printf(" %02X", ram[0x9000+i]); printf("\n");
    pad = 0; run(8);
  } else if (!strcmp(mode,"keyscancel")) {
    /* Změnit X a odejít B: nic se nesmí uložit. */
    run(30);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2);
    for (int i = 0; i < 2; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_UP; run(1); pad = 0; run(1); }
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2);
    for (int i = 0; i < 2; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_DOWN; run(1); pad = 0; run(1); }
    for (int i = 0; i < 5; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT; run(1); pad = 0; run(1); }
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_B; run(1); pad = 0; run(2);
    ppm("keyscancel.ppm");
  } else if (!strcmp(mode,"keysreset")) {
    run(30);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2);
    for (int i = 0; i < 2; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_UP; run(1); pad = 0; run(1); }
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2);
    for (int i = 0; i < 10; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_DOWN; run(1); pad = 0; run(1); }
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT; run(1); pad = 0; run(1);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_B; run(1); pad = 0; run(30);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_X; run(8);
    printf("X po resetu rows:"); for (int i=0;i<10;i++) printf(" %02X", ram[0x9000+i]); printf("\n");
    pad = 0; run(8);
  } else if (!strcmp(mode,"esmenu")) {
    run(30);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_UP; run(1); pad = 0; run(1);
    ppm("esmenu1.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2);
    ppm("esmenu2.ppm");
  } else if (!strcmp(mode,"typestr")) {
    /* argv[3]: text; '^' = Enter. Píše přes RETROK klávesy. */
    const char *txt = argc > 3 ? argv[3] : "";
    run(100);
    for (const char *p = txt; *p; ++p) {
      unsigned k; int sh = 0;
      if (*p == '^') k = RETROK_RETURN;
      else if (*p >= 'A' && *p <= 'Z') { k = RETROK_a + (*p - 'A'); sh = 1; }
      else if (*p == '+') { k = RETROK_EQUALS; sh = 1; }
      else if (*p == '"') { k = RETROK_QUOTE; sh = 1; }
      else k = (unsigned)*p;
      if (sh) key_down[RETROK_LSHIFT] = 1;
      key_down[k] = 1; run(4); key_down[k] = 0; key_down[RETROK_LSHIFT] = 0; run(4);
    }
    run(30); ppm("type.ppm");
  } else if (!strcmp(mode,"padtype")) {
    opt_btn_x = argc > 3 ? argv[3] : "5"; opt_updated = 1;
    run(100);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_X; run(6); pad = 0; run(20); ppm("type.ppm");
  } else if (!strcmp(mode,"type")) {
    /* argv[3]: "sim" = RShift+T naráz, "seq" = nejdřív RShift, pak T,
       "t" = jen T. Snímek obrazovky do type.ppm. */
    const char *how = argc > 3 ? argv[3] : "sim";
    run(100);
    if (!strcmp(how,"sim")) { key_down[RETROK_RSHIFT]=1; key_down[RETROK_t]=1; run(6); key_down[RETROK_t]=0; key_down[RETROK_RSHIFT]=0; }
    else if (!strcmp(how,"seq")) { key_down[RETROK_RSHIFT]=1; run(6); key_down[RETROK_t]=1; run(6); key_down[RETROK_t]=0; run(6); key_down[RETROK_RSHIFT]=0; }
    else if (!strcmp(how,"tap")) { key_down[RETROK_RSHIFT]=1; run(6); key_down[RETROK_RSHIFT]=0; run(6); key_down[RETROK_t]=1; run(6); key_down[RETROK_t]=0; }
    else { key_down[RETROK_t]=1; run(6); key_down[RETROK_t]=0; }
    run(20); ppm("type.ppm");
  } else if (!strcmp(mode,"switch")) {
    /* Změna EPROM za běhu: ViLi -> Tesla_V5 -> zpět, stroj se restartuje. */
    run(100); ppm("switch1.ppm");
    opt_eprom = "Tesla_V5"; opt_updated = 1; run(100); ppm("switch2.ppm");
    size_t sz = r_ssize(); void *st = malloc(sz); r_ser(st, sz);
    opt_eprom = "ViLi v27"; opt_updated = 1; run(100); ppm("switch3.ppm");
    printf("unser (Tesla pozice pod ViLi volbou) ok=%d\n", r_unser(st, sz));
    run(50); ppm("switch4.ppm");
  } else if (!strcmp(mode,"browse")) {
    /* Bez obsahu: menu, o úroveň výš, zpět do adresáře, nahrát soubor. */
    run(10);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2); ppm("browse1.ppm");
    for (int i = 0; i < 3; i++) { pad = 1u<<RETRO_DEVICE_ID_JOYPAD_UP; run(1); pad = 0; run(1); }
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2); ppm("browse2.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(2); ppm("browse3.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad = 0; run(30); ppm("browse4.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2); ppm("browse5.ppm");
  } else if (!strcmp(mode,"combo")) {
    run(10); unsigned long h0 = fbhash();
    pad = (1u<<RETRO_DEVICE_ID_JOYPAD_SELECT); run(2);
    pad |= (1u<<RETRO_DEVICE_ID_JOYPAD_X); run(2);      /* hotkey Select+X */
    pad = (1u<<RETRO_DEVICE_ID_JOYPAD_SELECT); run(1);
    pad = 0; run(3);
    printf("combo Select+X: menu %s\n", fbhash()==h0 || 1 ? "(viz combo.ppm)" : "");
    ppm("combo.ppm");
    pad = (1u<<RETRO_DEVICE_ID_JOYPAD_SELECT); run(2); pad = 0; run(2);
    ppm("single.ppm");
    pad = (1u<<RETRO_DEVICE_ID_JOYPAD_SELECT); run(2); pad = 0; run(4);   /* zavřít Selectem */
    ppm("closed.ppm");
  } else if (!strcmp(mode,"menuerr")) {
    run(10); pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2);
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad=0; run(2); ppm("menuerr.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_B; run(1); pad=0; run(2); ppm("menuclosed.ppm");
  } else if (!strcmp(mode,"menu")) {
    run(10); ppm("before_menu.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_SELECT; run(2); pad = 0; run(2); ppm("menu.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_DOWN; run(1); pad=0; run(1); ppm("menu2.ppm");
    pad = 1u<<RETRO_DEVICE_ID_JOYPAD_A; run(1); pad=0; run(20); ppm("after_menu.ppm");
  }
  return 0;
}
