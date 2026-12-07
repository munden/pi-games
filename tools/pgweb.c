/* pgweb.c - the web remote: a tiny HTTP server so a phone or laptop on the same network can see the Pi's screen
 * and touch it. Started by `tools/pg menu` (see `pg remote`). Plain C, POSIX only, one thread, no dependencies.
 *
 * It never talks to SDL. It forwards commands to whatever Pi Games program is running through the pipe made by
 * sdk/pg_remote.c and serves the small preview picture that program writes on request.
 *
 *   GET  /            the page
 *   POST /ev          command lines for the pipe (d/m/u fingers, p/P controller, q quit); the body is checked
 *   GET  /frame.bmp   the latest preview, and asks the program for the next one
 *   GET  /info        "<id>\n" of the running program, or empty
 *
 * There is no login: anyone who can reach the port can use the screen. It is meant for a home network; turn it
 * off with `pg remote off`.
 */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_CLIENTS 12
#define IN_CAP      8192

typedef struct {
    int    fd;
    char   in[IN_CAP];
    size_t in_n;
    char  *out;                 /* pending response */
    size_t out_n, out_off;
    bool   close_after;
    double last;
} Client;

static Client cl[MAX_CLIENTS];
static char   dir[96];
static int    pipe_fd = -1;
static unsigned down_mask;      /* fingers the browser has down */
static bool   pad_on;
static double last_input;

static const char PAGE[] =
"<!doctype html><html><head><meta charset=utf-8>"
"<meta name=viewport content='width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no'>"
"<title>Pi Games remote</title><style>"
"html,body{margin:0;height:100%;background:#10131c;color:#dfe6f5;font:15px system-ui,sans-serif;overscroll-behavior:none}"
"#bar{display:flex;gap:6px;padding:6px;flex-wrap:wrap;align-items:center}"
"button,select{font:inherit;color:#fff;background:#2b3550;border:0;border-radius:8px;padding:9px 12px}"
"button.on{background:#3d7be0}button.warn{background:#a23b3b}"
"#st{margin-left:auto;opacity:.75}"
"#wrap{position:relative;width:100%;max-width:calc((100vh - 60px)*16/9);margin:0 auto;aspect-ratio:16/9;background:#000;touch-action:none;user-select:none;-webkit-user-select:none}"
"#v{position:absolute;inset:0;width:100%;height:100%;image-rendering:auto;pointer-events:none}"
"#pad{position:absolute;inset:0;display:none}"
".z{position:absolute;border-radius:14px;background:rgba(16,22,44,.55);border:1px solid rgba(255,255,255,.6);color:#fff;display:flex;align-items:center;justify-content:center;font-weight:600}"
".z.dn{background:rgba(90,160,255,.55)}"
"#stick{left:3%;top:34%;width:30%;height:60%;border-radius:50%}"
"#knob{position:absolute;width:34%;height:34%;border-radius:50%;background:rgba(255,255,255,.8);left:33%;top:33%;pointer-events:none}"
"</style></head><body>"
"<div id=bar><button id=bt class=on>Touch</button><button id=bp>Controller</button>"
"<select id=res><option value=320>Small</option><option value=480>Medium</option><option value=640 selected>Sharp</option><option value=960>Full</option></select>"
"<select id=fps><option value=0>No picture</option><option value=1>1 / s</option><option value=3 selected>3 / s</option><option value=6>6 / s</option><option value=10>10 / s</option><option value=15>15 / s</option><option value=20>20 / s</option><option value=30>30 / s</option></select>"
"<button id=bf>Full screen</button><button id=bq class=warn>Exit game</button><span id=st>...</span></div>"
"<div id=wrap><img id=v alt=''><div id=pad>"
"<div class=z id=stick><div id=knob></div></div>"
"<div class=z data-b=64 style='left:36%;top:4%;width:12%;height:12%'>Back</div>"
"<div class=z data-b=128 style='left:52%;top:4%;width:12%;height:12%'>Start</div>"
"<div class=z data-t=4 style='left:3%;top:4%;width:22%;height:22%'>LT brake</div>"
"<div class=z data-t=5 style='left:75%;top:4%;width:22%;height:22%'>RT gas</div>"
"<div class=z data-b=16 style='left:27%;top:4%;width:8%;height:12%'>LB</div>"
"<div class=z data-b=32 style='left:66%;top:4%;width:8%;height:12%'>RB</div>"
"<div class=z data-b=8 style='left:78%;top:34%;width:13%;height:20%'>Y</div>"
"<div class=z data-b=4 style='left:68%;top:54%;width:13%;height:20%'>X</div>"
"<div class=z data-b=2 style='left:86%;top:54%;width:13%;height:20%'>B</div>"
"<div class=z data-b=1 style='left:76%;top:76%;width:15%;height:22%'>A</div>"
"<div class=z data-b=256 style='left:42%;top:40%;width:9%;height:16%'>&#9650;</div>"
"<div class=z data-b=512 style='left:42%;top:76%;width:9%;height:16%'>&#9660;</div>"
"<div class=z data-b=1024 style='left:36%;top:58%;width:9%;height:16%'>&#9664;</div>"
"<div class=z data-b=2048 style='left:48%;top:58%;width:9%;height:16%'>&#9654;</div>"
"</div></div><script>\n"
"'use strict';\n"
"const W=960,H=540,wrap=document.getElementById('wrap'),img=document.getElementById('v'),pad=document.getElementById('pad'),st=document.getElementById('st');\n"
"let q=[],busy=false,mode='touch',slots={},padS={ax:[0,0,0,0,0,0],held:0},padDirty=false,lastSend=0;\n"
"function send(l){q.push(l);pump();}\n"
"async function pump(){if(busy||!q.length)return;busy=true;const body=q.join('\\n')+'\\n';q=[];\n"
" try{const r=await fetch('/ev',{method:'POST',body});const t=await r.text();st.textContent=t.trim()||'nothing running';}catch(e){st.textContent='no connection';}\n"
" busy=false;lastSend=Date.now();if(q.length)pump();}\n"
"function pos(t){const r=wrap.getBoundingClientRect();return[Math.max(0,Math.min(W-1,(t.clientX-r.left)/r.width*W)).toFixed(1),Math.max(0,Math.min(H-1,(t.clientY-r.top)/r.height*H)).toFixed(1)];}\n"
"function slotFor(id){if(id in slots)return slots[id];for(let s=0;s<10;s++){if(!Object.values(slots).includes(s)){slots[id]=s;return s;}}return -1;}\n"
"function tdown(id,t){const s=slotFor(id);if(s<0)return;const p=pos(t);send('d '+s+' '+p[0]+' '+p[1]);}\n"
"function tmove(id,t){if(!(id in slots))return;const p=pos(t),l='m '+slots[id]+' '+p[0]+' '+p[1];\n"
" for(let i=q.length-1;i>=0;i--){if(q[i][0]!='m')break;if(q[i].startsWith('m '+slots[id]+' ')){q[i]=l;pump();return;}}send(l);}\n"
"function tup(id){if(!(id in slots))return;send('u '+slots[id]);delete slots[id];}\n"
"wrap.addEventListener('touchstart',e=>{e.preventDefault();if(mode!='touch')return;for(const t of e.changedTouches)tdown('t'+t.identifier,t);},{passive:false});\n"
"wrap.addEventListener('touchmove',e=>{e.preventDefault();if(mode!='touch')return;for(const t of e.changedTouches)tmove('t'+t.identifier,t);},{passive:false});\n"
"for(const n of['touchend','touchcancel'])wrap.addEventListener(n,e=>{e.preventDefault();if(mode!='touch')return;for(const t of e.changedTouches)tup('t'+t.identifier);},{passive:false});\n"
"let md=false;wrap.addEventListener('mousedown',e=>{if(mode!='touch')return;md=true;tdown('m',e);});\n"
"window.addEventListener('mousemove',e=>{if(md)tmove('m',e);});window.addEventListener('mouseup',()=>{if(md){md=false;tup('m');}});\n"
"function padSend(){padDirty=false;send('p 0 '+padS.ax.map(v=>v.toFixed(3)).join(' ')+' '+padS.held);}\n"
"function padSet(){if(!padDirty){padDirty=true;setTimeout(padSend,0);}}\n"
"const stick=document.getElementById('stick'),knob=document.getElementById('knob');\n"
"function stickAt(t){const r=stick.getBoundingClientRect();let x=((t.clientX-r.left)/r.width-.5)*2.4,y=((t.clientY-r.top)/r.height-.5)*2.4;const m=Math.hypot(x,y);if(m>1){x/=m;y/=m;}\n"
" padS.ax[0]=x;padS.ax[1]=y;knob.style.left=(33+x*33)+'%';knob.style.top=(33+y*33)+'%';padSet();}\n"
"function stickOff(){padS.ax[0]=0;padS.ax[1]=0;knob.style.left='33%';knob.style.top='33%';padSet();}\n"
"stick.addEventListener('touchstart',e=>{e.preventDefault();stickAt(e.changedTouches[0]);},{passive:false});\n"
"stick.addEventListener('touchmove',e=>{e.preventDefault();stickAt(e.changedTouches[0]);},{passive:false});\n"
"for(const n of['touchend','touchcancel'])stick.addEventListener(n,e=>{e.preventDefault();stickOff();},{passive:false});\n"
"let sm=false;stick.addEventListener('mousedown',e=>{sm=true;stickAt(e);});window.addEventListener('mousemove',e=>{if(sm)stickAt(e);});window.addEventListener('mouseup',()=>{if(sm){sm=false;stickOff();}});\n"
"function zone(el,on){el.classList.toggle('dn',on);if(el.dataset.b){const b=+el.dataset.b;padS.held=on?(padS.held|b):(padS.held&~b);}else padS.ax[+el.dataset.t]=on?1:0;padSet();}\n"
"for(const el of pad.querySelectorAll('[data-b],[data-t]')){\n"
" el.addEventListener('touchstart',e=>{e.preventDefault();zone(el,true);},{passive:false});\n"
" for(const n of['touchend','touchcancel'])el.addEventListener(n,e=>{e.preventDefault();zone(el,false);},{passive:false});\n"
" el.addEventListener('mousedown',()=>zone(el,true));el.addEventListener('mouseup',()=>zone(el,false));el.addEventListener('mouseleave',()=>{if(el.classList.contains('dn'))zone(el,false);});}\n"
"const keys={ArrowLeft:['a',0,-1],ArrowRight:['a',0,1],ArrowUp:['t',5],ArrowDown:['t',4],' ':['b',1],x:['b',4],b:['b',2],y:['b',8],Enter:['b',128],Backspace:['b',64]};\n"
"function key(e,on){if(mode!='pad')return;const k=keys[e.key];if(!k)return;e.preventDefault();\n"
" if(k[0]=='a')padS.ax[k[1]]=on?k[2]:(padS.ax[k[1]]==k[2]?0:padS.ax[k[1]]);else if(k[0]=='t')padS.ax[k[1]]=on?1:0;else padS.held=on?(padS.held|k[1]):(padS.held&~k[1]);padSet();}\n"
"window.addEventListener('keydown',e=>{if(!e.repeat)key(e,true);});window.addEventListener('keyup',e=>key(e,false));\n"
"function setMode(m){if(mode=='touch')for(const id of Object.keys(slots))tup(id);if(mode=='pad'&&m!='pad'){send('P 0');}\n"
" mode=m;pad.style.display=m=='pad'?'block':'none';document.getElementById('bt').classList.toggle('on',m=='touch');document.getElementById('bp').classList.toggle('on',m=='pad');if(m=='pad')padSend();}\n"
"document.getElementById('bt').onclick=()=>setMode('touch');document.getElementById('bp').onclick=()=>setMode('pad');\n"
"document.getElementById('bq').onclick=()=>{if(confirm('Leave the game that is running?'))send('q');};\n"
"document.getElementById('bf').onclick=()=>{const d=document.documentElement;if(document.fullscreenElement)document.exitFullscreen();else if(d.requestFullscreen)d.requestFullscreen();};\n"
"setInterval(()=>{if(Date.now()-lastSend>700){if(mode=='pad')padSend();else send('h');}},400);\n"
"let loading=false;const fps=document.getElementById('fps'),res=document.getElementById('res');try{res.value=localStorage.getItem('pgres')||640;}catch(e){}res.onchange=()=>{try{localStorage.setItem('pgres',res.value);}catch(e){}};try{fps.value=localStorage.getItem('pgfps')||3;}catch(e){}fps.onchange=()=>{try{localStorage.setItem('pgfps',fps.value);}catch(e){}};\n"
"function frame(){const f=+fps.value;if(!f){setTimeout(frame,500);return;}if(loading){setTimeout(frame,50);return;}loading=true;const t0=Date.now();const im=new Image();\n"
" im.onload=()=>{img.src=im.src;loading=false;setTimeout(frame,Math.max(0,1000/f-(Date.now()-t0)));};im.onerror=()=>{loading=false;setTimeout(frame,800);};im.src='/frame.bmp?w='+res.value+'&t='+t0;}\n"
"frame();\n"
"</script></body></html>";

static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }

/* Write to the running program. Opened again whenever needed: a new program makes a new reader. */
static bool pipe_write(const char *s, size_t n)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        if (pipe_fd < 0) {
            char path[160];
            snprintf(path, sizeof path, "%s/in", dir);
            pipe_fd = open(path, O_WRONLY | O_NONBLOCK | O_CLOEXEC);      /* ENXIO: nobody is reading */
            if (pipe_fd < 0) return false;
        }
        ssize_t w = write(pipe_fd, s, n);
        if (w == (ssize_t)n) return true;
        if (w < 0 && errno == EAGAIN) return true;                         /* pipe full: the program is busy, drop */
        close(pipe_fd); pipe_fd = -1;
    }
    return false;
}

static bool running(char *id, size_t cap)
{
    char path[160];
    snprintf(path, sizeof path, "%s/info", dir);
    FILE *f = fopen(path, "r");
    id[0] = 0;
    if (!f) return false;
    if (!fgets(id, (int)cap, f)) id[0] = 0;
    fclose(f);
    id[strcspn(id, "\r\n")] = 0;
    return pipe_write("", 0);
}

static void release_all(void)
{
    char b[32];
    for (int s = 0; s < 10; s++) if (down_mask & (1u << s)) { int n = snprintf(b, sizeof b, "u %d\n", s); pipe_write(b, (size_t)n); }
    down_mask = 0;
    if (pad_on) { pipe_write("P 0\n", 4); pad_on = false; }
}

/* Only well-formed commands reach the pipe. */
static void forward(char *body)
{
    for (char *ln = strtok(body, "\n"); ln; ln = strtok(NULL, "\n")) {
        char out[128]; int n = 0, a; float x, y, v[6]; unsigned held;
        if ((ln[0] == 'd' || ln[0] == 'm') && sscanf(ln + 1, "%d %f %f", &a, &x, &y) == 3 && a >= 0 && a < 10 && x >= 0 && x < 960 && y >= 0 && y < 540) {
            if (ln[0] == 'm' && !(down_mask & (1u << a))) continue;
            n = snprintf(out, sizeof out, "%c %d %.1f %.1f\n", ln[0], a, (double)x, (double)y);
            down_mask |= 1u << a;
        } else if (ln[0] == 'u' && sscanf(ln + 1, "%d", &a) == 1 && a >= 0 && a < 10) {
            n = snprintf(out, sizeof out, "u %d\n", a); down_mask &= ~(1u << a);
        } else if (ln[0] == 'p' && sscanf(ln + 1, "%d %f %f %f %f %f %f %u", &a, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &held) == 8 && a == 0) {
            for (int k = 0; k < 6; k++) v[k] = v[k] < -1 ? -1 : v[k] > 1 ? 1 : v[k];
            n = snprintf(out, sizeof out, "p 0 %.3f %.3f %.3f %.3f %.3f %.3f %u\n", (double)v[0], (double)v[1], (double)v[2], (double)v[3], (double)v[4], (double)v[5], held & 0x3FFFu);
            pad_on = true;
        } else if (ln[0] == 'P') { n = snprintf(out, sizeof out, "P 0\n"); pad_on = false; }
        else if (ln[0] == 'q' && ln[1] == 0) n = snprintf(out, sizeof out, "q\n");
        else if (ln[0] == 'h') { last_input = now_s(); continue; }            /* heartbeat */
        if (n > 0) { pipe_write(out, (size_t)n); last_input = now_s(); }
    }
}

static void respond(Client *c, const char *status, const char *type, const char *body, size_t n)
{
    char hd[256];
    int h = snprintf(hd, sizeof hd, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: %s\r\n\r\n",
                     status, type, n, c->close_after ? "close" : "keep-alive");
    free(c->out);
    c->out = malloc((size_t)h + n);
    if (!c->out) { c->out_n = 0; c->close_after = true; return; }
    memcpy(c->out, hd, (size_t)h);
    if (n) memcpy(c->out + h, body, n);
    c->out_n = (size_t)h + n; c->out_off = 0;
}

static void serve_frame(Client *c, int w)
{
    char path[160];
    snprintf(path, sizeof path, "%s/frame.bmp", dir);
    char ask[24];
    int an = snprintf(ask, sizeof ask, "s %d\n", w >= 960 ? 960 : w >= 640 ? 640 : w >= 480 ? 480 : 320);
    pipe_write(ask, (size_t)an);                             /* ask for the next one, at this width */
    FILE *f = fopen(path, "rb");
    if (!f) { respond(c, "404 Not Found", "text/plain", "no picture\n", 11); return; }
    static char buf[960 * 540 * 3 + 4096];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    respond(c, "200 OK", "image/bmp", buf, n);
}

/* One complete request is in c->in. */
static void handle(Client *c, size_t head_len, size_t body_len)
{
    char method[8] = "", path[64] = "";
    sscanf(c->in, "%7s %63s", method, path);
    char *q = strchr(path, '?'); if (q) *q = 0;
    int want_w = 320;
    if (q) { const char *wq = strstr(q + 1, "w="); if (wq) want_w = atoi(wq + 2); }
    char *body = c->in + head_len;
    char save = body[body_len]; body[body_len] = 0;
    char id[64];
    if (!strcmp(method, "GET") && (!strcmp(path, "/") || !strcmp(path, "/index.html"))) respond(c, "200 OK", "text/html; charset=utf-8", PAGE, sizeof PAGE - 1);
    else if (!strcmp(method, "GET") && !strcmp(path, "/frame.bmp")) serve_frame(c, want_w);
    else if (!strcmp(method, "GET") && !strcmp(path, "/info")) { running(id, sizeof id); size_t n = strlen(id); id[n] = '\n'; respond(c, "200 OK", "text/plain", id, n + 1); }
    else if (!strcmp(method, "POST") && !strcmp(path, "/ev")) {
        forward(body);
        bool up = running(id, sizeof id);
        size_t n = up ? strlen(id) : 0; id[n] = '\n';
        respond(c, "200 OK", "text/plain", id, n + 1);
    } else if (!strcmp(path, "/favicon.ico")) respond(c, "204 No Content", "text/plain", "", 0);
    else respond(c, "404 Not Found", "text/plain", "not found\n", 10);
    body[body_len] = save;
}

static void drop(Client *c) { if (c->fd >= 0) close(c->fd); free(c->out); memset(c, 0, sizeof *c); c->fd = -1; }

static void process(Client *c)
{
    while (c->fd >= 0 && !c->out) {
        char *end = strstr(c->in, "\r\n\r\n");
        if (!end) { if (c->in_n >= IN_CAP - 1) drop(c); return; }
        size_t head = (size_t)(end - c->in) + 4, clen = 0;
        for (char *p = c->in; p < end; p++)
            if ((p == c->in || p[-1] == '\n') && !strncasecmp(p, "Content-Length:", 15)) clen = (size_t)strtoul(p + 15, NULL, 10);
        if (clen > IN_CAP || head + clen > IN_CAP - 1) { drop(c); return; }
        if (c->in_n < head + clen) return;
        handle(c, head, clen);
        size_t used = head + clen;
        memmove(c->in, c->in + used, c->in_n - used + 1);
        c->in_n -= used;
    }
}

static void on_readable(Client *c)
{
    ssize_t r = read(c->fd, c->in + c->in_n, IN_CAP - 1 - c->in_n);
    if (r <= 0) { if (r < 0 && (errno == EAGAIN || errno == EINTR)) return; drop(c); return; }
    c->in_n += (size_t)r; c->in[c->in_n] = 0; c->last = now_s();
}

static void on_writable(Client *c)
{
    ssize_t w = write(c->fd, c->out + c->out_off, c->out_n - c->out_off);
    if (w < 0) { if (errno == EAGAIN || errno == EINTR) return; drop(c); return; }
    c->out_off += (size_t)w;
    if (c->out_off >= c->out_n) {
        free(c->out); c->out = NULL; c->out_n = c->out_off = 0;
        if (c->close_after) drop(c);
    }
}

int main(int argc, char **argv)
{
    int port = 8080;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else { fprintf(stderr, "usage: pgweb [--port N]\n"); return 2; }
    }
    signal(SIGPIPE, SIG_IGN);
    snprintf(dir, sizeof dir, "/dev/shm/pg-remote-%u", (unsigned)getuid());
    struct stat st;
    if (stat(dir, &st) != 0 && stat("/dev/shm", &st) != 0) snprintf(dir, sizeof dir, "/tmp/pg-remote-%u", (unsigned)getuid());

    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) { perror("socket"); return 1; }
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { 0 };
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons((uint16_t)port);
    if (bind(ls, (struct sockaddr *)&a, sizeof a) != 0) { perror("pgweb: bind"); return 1; }
    if (listen(ls, 8) != 0) { perror("listen"); return 1; }
    fcntl(ls, F_SETFL, fcntl(ls, F_GETFL) | O_NONBLOCK);
    for (int i = 0; i < MAX_CLIENTS; i++) cl[i].fd = -1;
    fprintf(stderr, "pgweb: listening on port %d\n", port);

    for (;;) {
        struct pollfd pf[MAX_CLIENTS + 1];
        int map[MAX_CLIENTS + 1], n = 0;
        pf[n].fd = ls; pf[n].events = POLLIN; map[n++] = -1;
        for (int i = 0; i < MAX_CLIENTS; i++) if (cl[i].fd >= 0) {
            pf[n].fd = cl[i].fd; pf[n].events = (short)(cl[i].out ? POLLOUT : POLLIN); map[n++] = i;
        }
        poll(pf, (nfds_t)n, 500);
        double t = now_s();
        if (pf[0].revents & POLLIN) {
            int fd = accept(ls, NULL, NULL);
            if (fd >= 0) {
                int slot = -1, oldest = 0;
                for (int i = 0; i < MAX_CLIENTS; i++) { if (cl[i].fd < 0) { slot = i; break; } if (cl[i].last < cl[oldest].last) oldest = i; }
                if (slot < 0) { drop(&cl[oldest]); slot = oldest; }
                fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
                setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
                memset(&cl[slot], 0, sizeof cl[slot]); cl[slot].fd = fd; cl[slot].last = t;
            }
        }
        for (int k = 1; k < n; k++) {
            Client *c = &cl[map[k]];
            if (c->fd < 0) continue;
            if (pf[k].revents & (POLLERR | POLLHUP | POLLNVAL)) { drop(c); continue; }
            if (pf[k].revents & POLLOUT) on_writable(c);
            if (c->fd >= 0 && !c->out && (pf[k].revents & POLLIN)) on_readable(c);
            if (c->fd >= 0 && !c->out && c->in_n) process(c);
        }
        for (int i = 0; i < MAX_CLIENTS; i++) if (cl[i].fd >= 0 && t - cl[i].last > 30) drop(&cl[i]);
        if ((down_mask || pad_on) && t - last_input > 2.5) release_all();      /* the browser went away mid-touch */
    }
}
