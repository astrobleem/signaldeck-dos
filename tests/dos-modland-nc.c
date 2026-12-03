/* Deterministic stand-in for mTCP's NC.EXE, for the DOS front-door test. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <io.h>

#define ROOT "/pub/modules/Video%20Game%20Music/"
#define LEAF ROOT "A%20Platform/"
#define PRO "/pub/modules/Protracker/"
#define PRO_LEAF PRO "Demo/"
#define LONG_TRACK "This%20is%20a%20realistic%20long%20track%20name%20that%20exceeds%20a%20classic%20DOS%20command%20tail%20for%20sure.vgz"
static const char index_html[] =
    "<a href=\"../\">Parent</a><a href=\"A%20Platform/\">A Platform</a>\n"
    "<a href=\"//bad.test/folder/\">External</a><a href=\"%2e%2e/\">Dot</a>\n"
    "<a href=\"S%2flink/\">Encoded slash</a><a href=\"S%255csecret/\">Double decode</A>\n"
    "<a href=\"%1B/\">Escape</a><a href=\"?C=N\">Query</a><A HREF=\"Zed/\">Zed</A>\n";
static const char leaf_html[] =
    "<a href=\"Raw.vgm\">R</a><a href=\"Tandy.vgz\">G</a>\n"
    "<a href=\"Corrupt.vgm\">B</a><a href=\"Other.vgz\">O</a>\n"
    "<a href=\"Bad.vgz\">N</a><a href=\"Huge.vgm\">H</a>\n"
    "<a href=\"WrongSize.vgm\">S</a><a href=\"" LONG_TRACK "\">L</a>\n";

static void headers(long size)
{
    printf("HTTP/1.0 200 OK\r\nContent-Length: %ld\r\n\r\n", size);
}

int main(int argc, char **argv)
{
    const char *u, *path, *body;
    char req[300], *p;
    unsigned char buf[1024];
    unsigned n;
    int head;
    long size;
    FILE *f;

    if(argc==4 && !strcmp(argv[1],"-quiet") && !strcmp(argv[2],"-10")) {
        static const char host[]="http://ftp.modland.com:80";
        if(strncmp(argv[3],host,sizeof(host)-1)) return 1;
        u=argv[3]+sizeof(host)-1;
        setmode(1,O_BINARY);
        if(!strcmp(u,PRO)) {fputs("<a href=\"Demo/\">Demo</a>",stdout);return 21;}
        if(!strcmp(u,PRO_LEAF)) {
            fputs("<a href=\"early%20light.mod\">Early Light</a>",stdout);return 21;
        }
        if(strcmp(u,PRO_LEAF "early%20light.mod")) return 45;
        f=fopen("EARLY.MOD","rb");
        if(!f) return 1;
        while((n=fread(buf,1,sizeof(buf),f))!=0)
            if(fwrite(buf,1,n,stdout)!=n) {fclose(f);return 1;}
        fclose(f);
        return 21;
    }
    if (argc != 7 || strcmp(argv[1], "-target") ||
        strcmp(argv[2], "ftp.modland.com") || strcmp(argv[3], "80") ||
        strcmp(argv[4], "-bin") || strcmp(argv[5], "-w"))
        return 1;
    setmode(0, O_BINARY);
    setmode(1, O_BINARY);
    if (!fgets(req, sizeof(req), stdin) || !(p = strstr(req, " HTTP/1.0\r\n")))
        return 1;
    *p = 0;
    head = !strncmp(req, "HEAD ", 5);
    if (!head && strncmp(req, "GET ", 4))
        return 1;
    u = req + (head ? 5 : 4);
    if (!strcmp(u, ROOT) || !strcmp(u, LEAF)) {
        if (head) return 1;
        body = strcmp(u, ROOT) ? leaf_html : index_html;
        headers(strlen(body));
        fputs(body, stdout);
        return 0;
    }
    if (!strcmp(u,PRO) || !strcmp(u,PRO_LEAF)) {
        if(head) return 1;
        body=!strcmp(u,PRO)?"<a href=\"Demo/\">Demo</a>":
             "<a href=\"early%20light.mod\">Early Light</a>";
        headers(strlen(body));fputs(body,stdout);return 0;
    }
    if (!strcmp(u, LEAF "Huge.vgm")) {
        if (!head) return 1;
        headers(614400L);
        return 0;
    }
    if (!strcmp(u,PRO_LEAF "early%20light.mod")) path="EARLY.MOD";
    else if (!strcmp(u, LEAF "Raw.vgm") || !strcmp(u, LEAF "WrongSize.vgm"))
        path = "RAW.BIN";
    else if (!strcmp(u, LEAF "Tandy.vgz") || !strcmp(u, LEAF LONG_TRACK))
        path = "TANDY.BIN";
    else if (!strcmp(u, LEAF "Corrupt.vgm")) path = "BADRAW.BIN";
    else if (!strcmp(u, LEAF "Other.vgz")) path = "OTHER.BIN";
    else if (!strcmp(u, LEAF "Bad.vgz")) path = "BADGZIP.BIN";
    else {
        fputs("HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n", stdout);
        return 0;
    }
    f = fopen(path, "rb");
    if (!f || fseek(f, 0L, SEEK_END)) return 1;
    size = ftell(f) - (head && !strcmp(u, LEAF "WrongSize.vgm"));
    headers(size);
    if (!head) {
        rewind(f);
        while ((n = fread(buf, 1, sizeof(buf), f)) != 0)
            if (fwrite(buf, 1, n, stdout) != n) return 1;
    }
    fclose(f);
    return 0;
}
