/* Text-only Modland reader. NC is a separately installed mTCP
 * executable; P_WAIT invokes it directly, never through COMMAND.COM.
 * Network data is not executable and never goes to the sound chip here. */
#include <ctype.h>
#include <errno.h>
#include <process.h>
#include <sys/stat.h>
#include "vgz.h"

#ifndef SD_MOD_HOST
#define SD_MOD_HOST "ftp.modland.com"
#endif
#ifndef SD_MOD_PORT
#define SD_MOD_PORT "80"
#endif
#define VGM_ROOT "/pub/modules/Video%20Game%20Music/"
#define MOD_ROOT "/pub/modules/Protracker/"
static const char *root;
#define MOD_URL 240
#define MOD_HEADER_MAX 8192UL
#define MOD_NO_LENGTH (~0UL)
#define MOD_LIST_MAX (4UL * 1024UL * 1024UL)
#define MOD_PER_PAGE 14

enum mod_kind { MOD_SKIP, MOD_DIR, MOD_VGM, MOD_VGZ, MOD_MODULE };
struct mod_item {
    char part[MOD_URL + 1];
    enum mod_kind kind;
};

/* Avoid dynamic allocation on 8088; retain only the visible page. */
static struct mod_item mod_items[MOD_PER_PAGE];
static unsigned mod_tmp_id;
static char mod_copy_buf[1024];

static int mod_hex(int ch)
{
    if ('0' <= ch && ch <= '9') return ch - '0';
    if ('A' <= ch && ch <= 'F') return ch - 'A' + 10;
    if ('a' <= ch && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

/* Accept a single relative path component, not complete/absolute URLs.
 * Decoding is for validation and display only, never for the request.
 * Do not let a second decode produce a path delimiter or control byte. */
static enum mod_kind mod_decode(const char *part, char *view)
{
    unsigned i = 0, j = 0, n = strlen(part);
    int ch, a, b, dir = n && part[n - 1] == '/';
    if (dir) --n;
    while (i < n) {
        ch = (unsigned char)part[i++];
        if (ch == '%') {
            if (i + 2 > n || (a = mod_hex(part[i++])) < 0 ||
                (b = mod_hex(part[i++])) < 0)
                return MOD_SKIP;
            ch = (a << 4) | b;
        } else if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                     (ch >= '0' && ch <= '9') || strchr("._-~()+!,'", ch))) {
            return MOD_SKIP;
        }
        if (ch < 32 || ch == 127 || strchr("/\\:%?#", ch))
            return MOD_SKIP;
        view[j++] = ch >= 128 ? '?' : (char)ch;
    }
    view[j] = 0;
    if (!j || !strcmp(view, ".") || !strcmp(view, ".."))
        return MOD_SKIP;
    if (dir) return MOD_DIR;
    if (j >= 4 && !stricmp(view + j - 4, ".vgm")) return MOD_VGM;
    if (j >= 4 && !stricmp(view + j - 4, ".vgz")) return MOD_VGZ;
    if (j >= 4 && !stricmp(view + j - 4, ".mod")) return MOD_MODULE;
    return MOD_SKIP;
}

/* The public index uses <a href="name"> on each row. Ignore annotations,
 * sorting controls, and any tags outside this narrow shape. A bounded
 * tag scanner also handles HTML where an anchor begins on a new line. */
static int mod_next(FILE *in, struct mod_item *item, char *view)
{
    static const char lead[] = "a href=";
    unsigned i, n;
    int c, quote;
    while ((c = fgetc(in)) != EOF) {
        if (c != '<') continue;
        for (i = 0; lead[i]; ++i) {
            c = fgetc(in);
            if (c == EOF || tolower((unsigned char)c) != lead[i]) break;
        }
        if (lead[i]) {
            if (c == '<') ungetc(c, in);
            continue;
        }
        quote = fgetc(in);
        if (quote != '"' && quote != '\'') continue;
        n = 0;
        while ((c = fgetc(in)) != EOF && c != quote) {
            if (n < MOD_URL + 1) {
                if (n < MOD_URL) item->part[n] = (char)c;
                ++n;
            }
            if (c == '<' || c == '\r' || c == '\n' || !c) {
                if (c == '<') ungetc(c, in);
                break;
            }
        }
        if (c != quote || !n || n > MOD_URL) continue;
        item->part[n] = 0;
        item->kind = mod_decode(item->part, view);
        if (item->kind != MOD_SKIP) return 1;
    }
    return 0;
}

static int mod_temp(char name[13])
{
    unsigned i;
    for (i = 0; i < 256; ++i) {
        int fd;
        sprintf(name, "SD%05u.TMP", mod_tmp_id++);
        fd = open(name, O_CREAT | O_EXCL | O_RDWR | O_BINARY,
                  S_IREAD | S_IWRITE);
        if (fd >= 0) return fd;
        if (errno != EEXIST) return -1;
    }
    return -1;
}

/* mTCP NC receives the request from a DOS file, so even deep paths
 * do not run into EXEC's 126-byte argument limit. Its stdout is only
 * the HTTP reply; no shell or arbitrary host or port is involved. */
static int mod_netcat(int req, int reply)
{
    static const char *const args[] = {
        "NC.EXE", "-target", SD_MOD_HOST, SD_MOD_PORT, "-bin", "-w", "45", NULL
    };
    int save_in, save_out, result = -1;
    fflush(stdout);
    save_in = dup(0);
    save_out = dup(1);
    if (save_in >= 0 && save_out >= 0) {
        if (dup2(req, 0) >= 0 && dup2(reply, 1) >= 0)
            result = spawnvp(P_WAIT, args[0], args);
        if (dup2(save_in, 0) < 0) result = -1;
        if (dup2(save_out, 1) < 0) result = -1;
    }
    if (save_in >= 0) close(save_in);
    if (save_out >= 0) close(save_out);
    return result;
}

static int mod_response(FILE *f, long size, unsigned long *length)
{
    int seen = 0;
    char line[512], *p, *end;
    long pos;
    unsigned n;
    if (!fgets(line, sizeof(line), f) || !strchr(line, '\n') ||
        (strncmp(line, "HTTP/1.0 200", 12) && strncmp(line, "HTTP/1.1 200", 12)) ||
        !strchr(" \r\n", line[12]) || !line[12])
        return 0;
    *length = MOD_NO_LENGTH;
    for (;;) {
        if (!fgets(line, sizeof(line), f) || !strchr(line, '\n')) return 0;
        n = strlen(line);
        if (n < 2 || line[n - 2] != '\r') return 0;
        pos = ftell(f);
        if (pos < 0 || pos > size || (unsigned long)pos > MOD_HEADER_MAX) return 0;
        if (!strcmp(line, "\r\n")) return 1;
        if (!strchr(line, ':') || line[0] == ' ' || line[0] == '\t') return 0;
        if (!strnicmp(line, "Transfer-Encoding:", 18) ||
            !strnicmp(line, "Content-Encoding:", 17)) return 0;
        if (strnicmp(line, "Content-Length:", 15)) continue;
        p = line + 15;
        while (*p == ' ' || *p == '\t') ++p;
        if (seen++ || *p < '0' || *p > '9') return 0;
        errno = 0;
        *length = strtoul(p, &end, 10);
        while (*end == ' ' || *end == '\t') ++end;
        if (errno || *length == MOD_NO_LENGTH || strcmp(end, "\r\n")) return 0;
    }
}

static int mod_http(const char *url, int head, char name[13],
                    unsigned long limit, unsigned long *length)
{
    char req[13], reply[13], message[MOD_URL + sizeof(SD_MOD_HOST) + 96];
    int a, b, dst, result, rc = -1;
    unsigned n, got;
    unsigned long bytes;
    long size, at;
    FILE *f = NULL;

    a = mod_temp(req);
    if (a < 0) goto fail;
    b = mod_temp(reply);
    if (b < 0) { close(a); unlink(req); goto fail; }
    sprintf(message, "%s %s HTTP/1.0\r\nHost: %s\r\n"
            "User-Agent: SignalDeck-DOS\r\nConnection: close\r\n\r\n",
            head ? "HEAD" : "GET", url, SD_MOD_HOST);
    n = strlen(message);
    result = write(a, message, n) == n && lseek(a, 0L, SEEK_SET) == 0L ?
             mod_netcat(a, b) : -1;
    close(a);
    unlink(req);
    size = lseek(b, 0L, SEEK_END);
    close(b);
    if (result) {
        puts(result < 0 ? "Could not run mTCP NC.EXE. Put it on PATH and set MTCPCFG." :
                         "Could not reach Modland. Check the packet driver and mTCP config.");
        unlink(reply);
        return -1;
    }

    if (size <= 0 || (unsigned long)size > limit + MOD_HEADER_MAX) goto done;
    f = fopen(reply, "rb");
    if (!f || !mod_response(f, size, length)) goto done;
    at = ftell(f);
    if (at < 0 || at > size) goto done;
    bytes = (unsigned long)(size - at);
    if (head) {
        if (!bytes && *length != MOD_NO_LENGTH && *length <= limit) rc = 0;
        goto done;
    }
    if (!bytes || bytes > limit || (*length != MOD_NO_LENGTH && *length != bytes))
        goto done;
    dst = mod_temp(name);
    if (dst < 0) goto done;
    while (bytes) {
        n = bytes > sizeof(mod_copy_buf) ? sizeof(mod_copy_buf) : (unsigned)bytes;
        got = fread(mod_copy_buf, 1, n, f);
        if (got != n || write(dst, mod_copy_buf, n) != n) break;
        bytes -= n;
    }
    rc = close(dst) || bytes ? -1 : 0;
    if (rc) unlink(name);
done:
    if (f) fclose(f);
    unlink(reply);
    if (rc) puts("Invalid or oversized HTTP reply; nothing saved.");
    return rc;
fail:
    puts("Could not create a temporary file in this directory.");
    return -1;
}

/* mTCP's NC can wrap a 16-bit pointer on a large HTTP transfer. HTGET
 * handles the larger ProTracker listings and tracks. Keep the existing
 * NC path for deep VGM URLs, which may exceed DOS's EXEC command tail. */
static int mod_htget(const char *path,char name[13],unsigned long limit,
                     unsigned long *bytes)
{
    char url[MOD_URL+sizeof(SD_MOD_HOST)+sizeof(SD_MOD_PORT)+12];
    const char *args[5];
    int dst, saved, result=-1;
    long length;
    sprintf(url,"http://%s:%s%s",SD_MOD_HOST,SD_MOD_PORT,path);
    if(strlen(url)+sizeof(" -quiet -10 ")>126) {
        puts("This ProTracker URL is too long for DOS HTGET. Try a shorter track path.");
        return -1;
    }
    dst=mod_temp(name);
    if(dst<0) {puts("Could not create a temporary download file.");return -1;}
    fflush(stdout);
    args[0]="HTGET.EXE";args[1]="-quiet";args[2]="-10";args[3]=url;args[4]=NULL;
    saved=dup(1);
    if(saved>=0) {
        if(dup2(dst,1)>=0) result=spawnvp(P_WAIT,args[0],args);
        if(dup2(saved,1)<0) result=-1;
        close(saved);
    }
    length=lseek(dst,0L,SEEK_END);
    close(dst);
    if(result==21 && length>0 && (unsigned long)length<=limit) {
        *bytes=(unsigned long)length;
        return 0;
    }
    unlink(name);
    puts(result<0?"Put mTCP HTGET.EXE on PATH to browse or play downloaded MODs.":
                  "Incomplete, unsupported, or oversized Modland reply; nothing saved.");
    return -1;
}

static int mod_raw(const char *file)
{
    struct vgm score;
    int fd = open(file, O_RDONLY | O_BINARY), ok;
    if (fd < 0) return 0;
    want_far = 0;
    ok = !tandy_score(fd, &score);
    close(fd);
    return ok;
}

static int mod_unpack(const char *file, char plain[13])
{
    FILE *in = fopen(file, "rb"), *out;
    int fd, ok;
    if (!in) return 0;
    fd = mod_temp(plain);
    if (fd < 0) { fclose(in); return 0; }
    out = fdopen(fd, "wb");
    if (!out) {
        close(fd);
        fclose(in);
        unlink(plain);
        return 0;
    }
    ok = !vgz_unpack(in, out, MAX_FILE);
    fclose(in);
    if (fclose(out)) ok = 0;
    if (!ok) unlink(plain);
    return ok;
}

/* Publish only through O_EXCL so neither DOS nor a redirector can
 * replace an existing track when an auto-generated name collides. */
static int mod_publish(const char *tmp, const char *ext, char file[13])
{
    int dst = -1, src;
    unsigned i;
    int n, ok = 0;
    src = open(tmp, O_RDONLY | O_BINARY);
    if (src < 0) return 0;
    for (i = 1; i <= 999; ++i) {
        sprintf(file, "TRACK%03u.%s", i, ext);
        dst = open(file, O_WRONLY | O_CREAT | O_EXCL | O_BINARY,
                   S_IREAD | S_IWRITE);
        if (dst >= 0 || errno != EEXIST) break;
    }
    if (dst >= 0) {
        while ((n = read(src, mod_copy_buf, sizeof(mod_copy_buf))) > 0)
            if (write(dst, mod_copy_buf, n) != n) break;
        ok = !n;
        if (close(dst) != 0) ok = 0;
        if (!ok) unlink(file);
    }
    close(src);
    return ok;
}

static int mod_line(char *buffer, unsigned size)
{
    char *newline;
    int ch;
    fflush(stdout);
    if (!fgets(buffer, size, stdin)) return 0;
    newline = strpbrk(buffer, "\r\n");
    if (newline) *newline = 0;
    else {
        while ((ch = getchar()) != EOF && ch != '\n') ;
        *buffer = 0;
    }
    return 1;
}

static char dos_mod_helper[128] = "SDMOD.EXE";

static void init_mod_helper(const char *self)
{
    const char *p=self, *dir=self;
    unsigned n;
    for(;*p;++p) if(*p=='\\' || *p=='/' || *p==':') dir=p+1;
    n=(unsigned)(dir-self);
    if(n && n+sizeof("SDMOD.EXE")<=sizeof(dos_mod_helper)) {
        memcpy(dos_mod_helper,self,n);
        strcpy(dos_mod_helper+n,"SDMOD.EXE");
    }
}

static int is_mod(const char *file)
{
    unsigned n=strlen(file);
    return n>4 && !stricmp(file+n-4,".MOD");
}

static int run_mod(const char *file,int check)
{
    const char *args[4];
    args[0]=dos_mod_helper;args[1]=check?"--check":"--sb";args[2]=file;args[3]=NULL;
    fflush(stdout);
    return spawnv(P_WAIT,args[0],args);
}

static void play_mod(const char *file)
{
    char choice[12];
    if(access(dos_mod_helper,0)!=0) {
        puts("MOD playback is not installed; saved file kept.");
        return;
    }
    if(run_mod(file,1)!=0) {
        puts("MOD playback skipped; saved file kept.");
        return;
    }
    if(!getenv("BLASTER")) {
        puts("Configure BLASTER for Sound Blaster playback; saved file kept.");
        return;
    }
    puts("S Sound Blaster (real-time MOD)");
    printf("Choice (Enter keeps the file without playing): ");
    if(mod_line(choice,sizeof(choice)) && !stricmp(choice,"s"))
        if(run_mod(file,0)!=0) puts("Unable to play this MOD; saved file kept.");
}

static void mod_download(const char *url, enum mod_kind kind)
{
    char tmp[13], plain[13], dest[13], answer[12];
    const char *save = tmp, *ext = "VGM";
    unsigned long size, declared;
    int ok, unpacked = 0;
    FILE *data;
    long n = -1;

    if (kind == MOD_MODULE) {
        printf("Download this track? (y/N) ");
        if(!mod_line(answer,sizeof(answer)) || stricmp(answer,"y")) return;
    }
    if (kind == MOD_VGZ) {
        puts("SignalDeck will unpack VGZ and check Tandy compatibility.");
        puts("Other chips are saved as VGZ for later, not converted.");
        printf("Download this track? (y/N) ");
        if (!mod_line(answer, sizeof(answer)) || stricmp(answer, "y"))
            return;
    }
    if(kind==MOD_MODULE) {
        if(mod_htget(url,tmp,MAX_FILE,&size)) return;
    } else {
        if (mod_http(url, 1, tmp, MAX_FILE, &size)) return;
        if (size < (kind == MOD_VGM ? 65UL : 20UL)) {
            puts("No usable Content-Length (limit 512 KiB); track not fetched.");
            return;
        }
        if (mod_http(url, 0, tmp, size, &declared)) return;
    }
    data = fopen(tmp, "rb");
    if (data) {
        if (!fseek(data, 0L, SEEK_END)) n = ftell(data);
        fclose(data);
    }
    ok = n >= 0 && (unsigned long)n == size;
    if (ok && kind == MOD_VGZ) {
        ok = unpacked = mod_unpack(tmp, plain);
        if (ok && mod_raw(plain))
            save = plain;
        else
            ext = "VGZ";
    } else if (ok && kind == MOD_MODULE) {
        ext = "MOD";
    } else if (ok) {
        ok = mod_raw(tmp);
    }
    if (!ok)
        puts("Not a complete supported Tandy VGM or VGZ archive; nothing saved.");
    else if (mod_publish(save, ext, dest)) {
        printf("Saved %s\n", dest);
        if (!strcmp(ext, "VGM")) printf("Play with SIGNAL /TANDY %s\n", dest);
        else if(!strcmp(ext,"MOD")) play_mod(dest);
        else puts("Archived only. This score does not pass the Tandy PSG check.");
    } else
        puts("Could not save a new TRACKnnn file.");
    if (unpacked) unlink(plain);
    unlink(tmp);
}

static int mod_contains(const char *name, const char *search)
{
    unsigned len = strlen(search);
    for (; *name; ++name)
        if (!strnicmp(name, search, len)) return 1;
    return !len;
}

static void mod_back(char *url)
{
    char *slash;
    if (strlen(url) <= strlen(root)) return;
    url[strlen(url) - 1] = 0;
    slash = strrchr(url, '/');
    slash[1] = 0;
}

static unsigned mod_page(FILE *in, const char *url, const char *filter,
                         unsigned page, int *more)
{
    struct mod_item item;
    char view[MOD_URL + 1];
    unsigned seen = 0, printed = 0, start = page * MOD_PER_PAGE;
    *more = 0;
    rewind(in);
    printf("\nModland %s / %.56s\n",strcmp(root,MOD_ROOT)?"VGM":"ProTracker",url+strlen(root));
    if (*filter) printf("Filter: %.60s\n", filter);
    while (mod_next(in, &item, view)) {
        const char *label;
        if (!mod_contains(view, filter)) continue;
        if (seen++ < start) continue;
        if (printed == MOD_PER_PAGE) { *more = 1; break; }
        label = item.kind == MOD_DIR ? "/" : item.kind == MOD_VGZ ? " [VGZ]" :
                item.kind == MOD_MODULE ? " [MOD]" : " [VGM]";
        mod_items[printed++] = item;
        printf(" %2u  %.60s%s\n", printed, view, label);
    }
    if (!printed) puts("No matching folders or tracks.");
    return printed;
}

static int dos_modland(int modules)
{
    char url[MOD_URL + 1], selected[MOD_URL + 1];
    char tmp[13], line[64], filter[63], *end;
    int quit = 0, more, newdir;
    unsigned page, shown;
    long n;
    unsigned long declared;
    FILE *listing;

    if (!getenv("MTCPCFG")) {
        puts("Modland needs a packet driver, MTCPCFG, and mTCP HTGET.EXE and NC.EXE on PATH.");
        return 1;
    }
    root=modules?MOD_ROOT:VGM_ROOT;
    strcpy(url,root);
    while (!quit) {
        if ((!strcmp(root,MOD_ROOT)?mod_htget(url,tmp,MOD_LIST_MAX,&declared):
             mod_http(url,0,tmp,MOD_LIST_MAX,&declared))) {
            if (!strcmp(url, root)) return 1;
            mod_back(url);
            continue;
        }
        listing = fopen(tmp, "rb");
        if (!listing) { unlink(tmp); return 1; }
        page = 0;
        *filter = 0;
        newdir = 0;
        while (!quit && !newdir) {
            shown = mod_page(listing, url, filter, page, &more);
            printf("Number, /filter, M MOD, V VGM, B back, Q quit%s%s: ",
                   more ? ", N next" : "", page ? ", P previous" : "");
            if (!mod_line(line, sizeof(line)) || !stricmp(line, "q"))
                quit = 1;
            else if (!stricmp(line, "b")) {
                if (!strcmp(url, root)) quit = 1;
                else { mod_back(url); newdir = 1; }
            } else if (!stricmp(line,"m") || !stricmp(line,"v")) {
                root=tolower((unsigned char)line[0])=='m'?MOD_ROOT:VGM_ROOT;
                strcpy(url,root);
                newdir=1;
            } else if (!stricmp(line, "n") && more)
                ++page;
            else if (!stricmp(line, "p") && page)
                --page;
            else if (*line == '/') {
                strcpy(filter, line + 1);
                page = 0;
            } else {
                n = strtol(line, &end, 10);
                if (*end || n < 1 || (unsigned long)n > shown) continue;
                --n;
                if (strlen(url) + strlen(mod_items[n].part) > MOD_URL) {
                    puts("This archive path exceeds the DOS browser limit.");
                    continue;
                }
                strcpy(selected, url);
                strcat(selected, mod_items[n].part);
                if (mod_items[n].kind == MOD_DIR) {
                    strcpy(url, selected);
                    newdir = 1;
                } else {
                    mod_download(selected, mod_items[n].kind);
                }
            }
        }
        fclose(listing);
        unlink(tmp);
    }
    return 0;
}
