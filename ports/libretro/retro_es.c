// =====================================================================
// retro_es.c — přidání/odebrání systému stroje v EmulationStation.
// ---------------------------------------------------------------------
// Postup (shodný s ROCKNIX FAQ, jen ho udělá jádro samo):
//   1. najít es_systems.cfg (zkouší se několik známých míst, protože
//      proces RetroArche nemusí mít HOME=/storage),
//   2. přečíst obsah (je-li to symlink, obsah jeho cíle),
//   3. odstranit starý blok picoM8 (mezi značkami) — idempotence,
//   4. vložit nový blok před </systemList>,
//   5. zapsat přes dočasný soubor + rename; symlink tím nahradí vlastní
//      kopie. Úplně první obsah se zálohuje jako es_systems.cfg.picom8-orig.
//
// Příkaz spouští RetroArch přímo s cestou k tomuto jádru, kterou vrátí
// frontend (GET_LIBRETRO_PATH). Proto se po každé nové verzi jádra
// (nové jméno souboru) instalace spouští znovu.
//
// Schválně bez stat()/lstat(): od glibc 2.33 jsou to nové symboly.
// =====================================================================
#include "retro_es.h"

#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <sys/stat.h>   // jen mkdir(), ten je ve staré glibc
#include <unistd.h>

// Značky bloku nesou jméno stroje, takže bloky Ondry, SORDu a dalších
// v jednom souboru vedle sebe nezávisle žijí. Text značky Ondry je
// shodný s verzemi 0.7–0.10, starý blok se tedy najde a nahradí.
static char BEGIN_MARK[96];
static char END_MARK[64];
#define MAX_CFG    (4u * 1024u * 1024u)

static char *read_all(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = NULL;
    size_t cap = 0, n = 0;
    for (;;) {
        if (n + 4096 + 1 > cap) {
            size_t nc = cap ? cap * 2 : 65536;
            if (nc > MAX_CFG) { free(buf); fclose(f); return NULL; }
            char *nb = (char *)realloc(buf, nc);
            if (!nb) { free(buf); fclose(f); return NULL; }
            buf = nb;
            cap = nc;
        }
        size_t r = fread(buf + n, 1, 4096, f);
        n += r;
        if (r < 4096) break;
    }
    int err = ferror(f);
    fclose(f);
    if (err) { free(buf); return NULL; }
    buf[n] = '\0';
    *len = n;
    return buf;
}

static int write_all(const char *path, const char *data, size_t len) {
    char tmp[1100];
    if (snprintf(tmp, sizeof tmp, "%s.picom8-tmp", path) >= (int)sizeof tmp)
        return 0;
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, len, f) == len;
    ok = (fflush(f) == 0) && ok;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { unlink(tmp); return 0; }
    // rename() nahradí i symlink samotný, cíl symlinku zůstane netknutý.
    if (rename(tmp, path) != 0) { unlink(tmp); return 0; }
    return 1;
}

static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

// Odstraní blok mezi značkami včetně jednoho následujícího konce řádku.
static void strip_block(char *cfg) {
    char *b, *e;
    while ((b = strstr(cfg, BEGIN_MARK)) && (e = strstr(b, END_MARK))) {
        e += strlen(END_MARK);
        if (*e == '\r') ++e;
        if (*e == '\n') ++e;
        // Odsazení před značkou (mezery/taby od začátku řádku) taky pryč.
        while (b > cfg && (b[-1] == ' ' || b[-1] == '\t')) --b;
        memmove(b, e, strlen(e) + 1);
    }
}

// Escapování pro XML (cesta k jádru může obsahovat & a podobně).
static void xml_escape(char *dst, size_t size, const char *src) {
    size_t n = 0;
    for (; *src && n + 7 < size; ++src) {
        const char *rep = NULL;
        switch (*src) {
        case '&': rep = "&amp;"; break;
        case '<': rep = "&lt;"; break;
        case '>': rep = "&gt;"; break;
        case '"': rep = "&quot;"; break;
        default: break;
        }
        if (rep) { size_t l = strlen(rep); memcpy(dst + n, rep, l); n += l; }
        else dst[n++] = *src;
    }
    dst[n] = '\0';
}

// ---------------------------------------------------------------------
// Protokol: <roms_dir>/picom8-es.log (např. /storage/roms/ondra). Hlášky frontendu nemusí
// být vidět (notifikace RetroArche bývají vypnuté), soubor ve FileManu
// ano. Protokol zachycuje i ukázku <command> z cizích systémů — podle ní
// se dá spouštěcí příkaz přizpůsobit konkrétní distribuci.
// ---------------------------------------------------------------------
static FILE *es_log;

static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...) {
    if (!es_log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(es_log, fmt, ap);
    va_end(ap);
    fputc('\n', es_log);
}

static void log_dir(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) { logf_("  [%s] nelze otevřít (%s)", dir, strerror(errno)); return; }
    logf_("  [%s]:", dir);
    struct dirent *e;
    int n = 0;
    while ((e = readdir(d)) != NULL && n < 40) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char full[1100], target[1024];
        snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
        ssize_t t = readlink(full, target, sizeof target - 1);
        if (t > 0) { target[t] = '\0'; logf_("    %s -> %s", e->d_name, target); }
        else logf_("    %s%s", e->d_name, e->d_type == DT_DIR ? "/" : "");
        ++n;
    }
    closedir(d);
}

// Prvních pár <command> z konfigurace, kvůli formátu spouštění.
static void log_commands(const char *cfg) {
    const char *p = cfg;
    for (int n = 0; n < 4 && (p = strstr(p, "<command>")); ++n) {
        const char *e = strstr(p, "</command>");
        if (!e) break;
        int len = (int)(e - p) + 10;
        if (len > 300) len = 300;
        logf_("    %.*s", len, p);
        p = e;
    }
}

// Zápis bloku do jedné konfigurace. Vrací 1 při úspěchu.
static int patch_one(const char *cfg_path, const char *block, int install) {
    char orig_path[1200];
    if (strlen(cfg_path) + 13 >= sizeof orig_path) {
        logf_("  cesta je příliš dlouhá");
        return 0;
    }
    memcpy(orig_path, cfg_path, strlen(cfg_path));
    memcpy(orig_path + strlen(cfg_path), ".picom8-orig", 13);

    char target[1024];
    ssize_t lt = readlink(cfg_path, target, sizeof target - 1);
    if (lt > 0) { target[lt] = '\0'; logf_("  symlink -> %s", target); }

    size_t len = 0;
    char *cfg = read_all(cfg_path, &len);
    if (!cfg) { logf_("  nelze přečíst (%s)", strerror(errno)); return 0; }
    logf_("  %zu B, ukázka příkazů:", len);
    log_commands(cfg);

    if (!strstr(cfg, "<systemList") || !strstr(cfg, "</systemList>")) {
        logf_("  chybí <systemList> — přeskočeno");
        free(cfg);
        return 0;
    }

    if (!file_exists(orig_path) && !strstr(cfg, BEGIN_MARK)) {
        if (!write_all(orig_path, cfg, len)) {
            logf_("  zálohu nelze zapsat (%s)", strerror(errno));
            free(cfg);
            return 0;
        }
        logf_("  záloha: %s", orig_path);
    }

    strip_block(cfg);
    char *end = strstr(cfg, "</systemList>");
    size_t headlen = (size_t)(end - cfg), blen = strlen(block), tail = strlen(end);
    char *out = (char *)malloc(headlen + blen + tail + 1);
    if (!out) { free(cfg); logf_("  málo paměti"); return 0; }
    memcpy(out, cfg, headlen);
    memcpy(out + headlen, block, blen);
    memcpy(out + headlen + blen, end, tail + 1);
    free(cfg);

    int ok = write_all(cfg_path, out, headlen + blen + tail);
    free(out);
    if (!ok) { logf_("  nelze zapsat (%s)", strerror(errno)); return 0; }
    logf_("  %s", install ? "systém zapsán" : "systém odebrán");
    return 1;
}

int retro_es_install(retro_environment_t env, const retro_es_info_t *es,
                     int install, char *msg, size_t msg_size) {
    snprintf(BEGIN_MARK, sizeof BEGIN_MARK,
             "<!-- picoM8 %s BEGIN (spravuje jádro picoM8) -->", es->label);
    snprintf(END_MARK, sizeof END_MARK, "<!-- picoM8 %s END -->", es->label);

    DIR *rd = opendir(es->roms_dir);
    if (rd) closedir(rd);
    else mkdir(es->roms_dir, 0755);
    char log_path[1100];
    snprintf(log_path, sizeof log_path, "%s/picom8-es.log", es->roms_dir);
    es_log = fopen(log_path, "w");

    const char *home = getenv("HOME");
    logf_("picoM8 %s — instalace do EmulationStation (%s)", es->label,
          install ? "přidat" : "odebrat");
    logf_("HOME=%s USER=%s", home ? home : "(nic)",
          getenv("USER") ? getenv("USER") : "(nic)");

    const char *core = NULL;
    if (env) env(RETRO_ENVIRONMENT_GET_LIBRETRO_PATH, &core);
    logf_("jádro: %s", core ? core : "(neznámé)");

    char block[4096] = "";
    if (install) {
        if (!core || !*core) {
            logf_("cesta k jádru neznámá — konec");
            if (es_log) fclose(es_log), es_log = NULL;
            snprintf(msg, msg_size, "Cesta k jádru neznámá");
            return 0;
        }
        // RetroArch na ROCKNIXu spouští jádra z /tmp/cores (overlay
        // skládaný při startu). Je-li stejný soubor v /storage/cores,
        // zapíše se trvalá cesta.
        char stable[1100];
        const char *base = strrchr(core, '/');
        if (!strncmp(core, "/tmp/cores/", 11) && base &&
            snprintf(stable, sizeof stable, "/storage/cores%s", base)
                < (int)sizeof stable &&
            file_exists(stable))
            core = stable;
        logf_("jádro v příkazu: %s", core);

        char core_x[2048];
        xml_escape(core_x, sizeof core_x, core);
        snprintf(block, sizeof block,
            "  %s\n"
            "  <system>\n"
            "    <name>%s</name>\n"
            "    <fullname>%s</fullname>\n"
            "    <manufacturer>%s</manufacturer>\n"
            "    <release>%s</release>\n"
            "    <hardware>computer</hardware>\n"
            "    <path>%s</path>\n"
            "    <extension>%s</extension>\n"
            "    <command>retroarch -L \"%s\" %%ROM%%</command>\n"
            "    <platform>%s</platform>\n"
            "    <theme>%s</theme>\n"
            "  </system>\n"
            "  %s\n",
            BEGIN_MARK, es->name, es->fullname, es->manufacturer,
            es->release, es->roms_dir, es->extensions, core_x,
            es->name, es->name, END_MARK);
    }

    // Kandidáti. Duplicity (stejná cesta přes HOME i natvrdo) se přeskočí.
    char cand[4][1100];
    int nc = 0;
    if (home && *home)
        snprintf(cand[nc++], sizeof cand[0],
                 "%s/.config/emulationstation/es_systems.cfg", home);
    snprintf(cand[nc++], sizeof cand[0],
             "/storage/.config/emulationstation/es_systems.cfg");
    snprintf(cand[nc++], sizeof cand[0],
             "/storage/.emulationstation/es_systems.cfg");

    logf_("adresáře:");
    log_dir("/storage/.config/emulationstation");
    log_dir("/storage/.emulationstation");
    log_dir("/usr/config/emulationstation");

    int done = 0, found = 0;
    for (int i = 0; i < nc; ++i) {
        int dup = 0;
        for (int j = 0; j < i; ++j) if (!strcmp(cand[i], cand[j])) dup = 1;
        if (dup) continue;
        logf_("kandidát %s", cand[i]);
        if (!file_exists(cand[i])) { logf_("  neexistuje"); continue; }
        ++found;
        done += patch_one(cand[i], block, install);
    }

    if (es_log) { fclose(es_log); es_log = NULL; }

    // EmulationStation systém bez her v kolotoči neukáže. Hra = soubor
    // s příponou z es->extensions (porovnává se bez ohledu na velikost).
    int games = 0;
    if (install && done) {
        DIR *gd = opendir(es->roms_dir);
        struct dirent *ge;
        while (gd && (ge = readdir(gd)) != NULL && !games) {
            const char *dot = strrchr(ge->d_name, '.');
            if (!dot || ge->d_name[0] == '.') continue;
            const char *p = es->extensions;
            size_t dl = strlen(dot);
            while (*p && !games) {
                while (*p == ' ') ++p;
                size_t el = strcspn(p, " ");
                if (el == dl && strncasecmp(p, dot, el) == 0) games = 1;
                p += el;
            }
        }
        if (gd) closedir(gd);
    }

    if (!found)
        snprintf(msg, msg_size, "es_systems.cfg nenalezen, viz picom8-es.log");
    else if (done && install && !games)
        snprintf(msg, msg_size, "Přidán, ale %s nemá hry",
                 strstr(es->roms_dir, "roms/") ? strstr(es->roms_dir, "roms/")
                                               : es->roms_dir);
    else if (!done)
        snprintf(msg, msg_size, "Zápis selhal, viz picom8-es.log");
    else
        snprintf(msg, msg_size, install
                 ? "%s přidán. Restartuj zařízení."
                 : "%s odebrán. Restartuj zařízení.", es->label);
    return done > 0;
}
