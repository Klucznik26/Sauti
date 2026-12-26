/* Run only via test_rmt_window_x11.sh in a private virtual Xwayland session.
 * Exercise the shipped application through targeted X11 events and the Xdnd protocol. */
#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "rmt_player_fixture.h"
#include "rmt_v2_song_fixture.h"

static Display *display;
static Window source,target,keyboard;

static void fail(const char *msg){
    fprintf(stderr,"FAIL RMT window: %s\n",msg);
    exit(1);
}

static void tick(void){
    struct timespec t={0,20000000};
    nanosleep(&t,NULL);
}

static Atom atom(const char *name){return XInternAtom(display,name,False);}

static int xerror(Display *d,XErrorEvent *e){
    /* The file browser can close between XQueryTree and XFetchName. */
    if(e->error_code==BadWindow && e->request_code==X_GetProperty)return 0;
    char text[256];
    XGetErrorText(d,e->error_code,text,sizeof text);
    fail(text);
    return 0;
}

static Window wait_title(const char *part){
    for(int trial=0;trial<200;trial++){
        Window root,parent,*list=NULL;
        unsigned n=0;
        if(!XQueryTree(display,DefaultRootWindow(display),&root,&parent,&list,&n))fail("window tree");
        for(unsigned i=0;i<n;i++){
            char *title=NULL;
            if(!XFetchName(display,list[i],&title))continue;
            if(title && strstr(title,part)){
                Window match=list[i];
                printf("window: %s\n",title);
                fflush(stdout);
                XFree(title);
                XFree(list);
                return match;
            }
            XFree(title);
        }
        XFree(list);
        tick();
    }
    fail(part);
    return None;
}

static void key(KeySym symbol,int down){
    XEvent event={0};
    event.xkey=(XKeyEvent){.type=down?KeyPress:KeyRelease,.display=display,.window=keyboard,
        .root=DefaultRootWindow(display),.same_screen=True,.keycode=XKeysymToKeycode(display,symbol),
        .state=symbol==XK_o?ControlMask:0,.time=CurrentTime};
    if(!XSendEvent(display,keyboard,False,down?KeyPressMask:KeyReleaseMask,&event))fail("key");
    XFlush(display);
}

static void press(KeySym symbol){
    key(symbol,True);
    key(symbol,False);
    tick();
}

static void message(const char *type,long a,long b,long c,long d){
    XEvent event={0};
    event.xclient.type=ClientMessage;
    event.xclient.window=target;
    event.xclient.message_type=atom(type);
    event.xclient.format=32;
    long *data=event.xclient.data.l;
    data[0]=source;data[1]=a;data[2]=b;data[3]=c;data[4]=d;
    if(!XSendEvent(display,target,False,NoEventMask,&event))fail(type);
    XFlush(display);
}

static void drop(const char *uri){
    Atom selection=atom("XdndSelection"),mime=atom("text/uri-list");
    XSetSelectionOwner(display,selection,source,CurrentTime);
    message("XdndEnter",5L<<24,mime,0,0);
    message("XdndPosition",0,(600L<<16)|400,CurrentTime,atom("XdndActionCopy"));
    int sent=0;
    for(int i=0;i<200;i++){
        while(XPending(display)){
            XEvent e;
            XNextEvent(display,&e);
            if(e.type==ClientMessage && e.xclient.message_type==atom("XdndStatus")){
                if(!(e.xclient.data.l[1]&1))fail("drop refused");
                message("XdndDrop",0,CurrentTime,0,0);
            }else if(e.type==SelectionRequest){
                XSelectionRequestEvent *r=&e.xselectionrequest;
                if(r->selection!=selection || r->target!=mime || !r->property)fail("URI request");
                XChangeProperty(display,r->requestor,r->property,mime,8,PropModeReplace,
                                (const unsigned char *)uri,(int)strlen(uri));
                XEvent reply={0};
                reply.xselection=(XSelectionEvent){.type=SelectionNotify,.requestor=r->requestor,
                    .selection=selection,.target=mime,.property=r->property,.time=r->time};
                XSendEvent(display,r->requestor,False,NoEventMask,&reply);
                XFlush(display);
                sent=1;
            }else if(e.type==ClientMessage && e.xclient.message_type==atom("XdndFinished")){
                if(!sent)fail("missing URI transfer");
                return;
            }
        }
        tick();
    }
    fail("drop timeout");
}

static void open_browser(void){
    keyboard=target;
    key(XK_Control_L,True);press(XK_o);key(XK_Control_L,False);
    keyboard=wait_title("/music");
    tick();tick();
}

static void open_module(void){
    open_browser();
    press(XK_Down);press(XK_Down);
    wait_title(" |  test.rmt");
    press(XK_Return);
    keyboard=wait_title(getenv("SAUTI_TEST_V2")?"test.rmt [Drop .rmtmap]":"test.rmt [POKEY default F8]");
}

int main(void){
    const char *home=getenv("HOME");
    if(!getenv("SAUTI_VIRTUAL_RMT_TEST") || !home || chdir(home))fail("private session required");
    display=XOpenDisplay(NULL);
    if(!display)fail("display");
    XSetErrorHandler(xerror);
    source=XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,1,1,0,0,0);
    bool legacy=getenv("SAUTI_TEST_V0")!=NULL;
    bool v2=getenv("SAUTI_TEST_V2")!=NULL;
    uint8_t bytes[512];
    size_t size=v2 ? rmt_v2_needs_map_fixture(bytes,8,1) : legacy ? named_fixture(bytes,true,true) : fixture(bytes,false);
    unsigned last=bytes[4]+256u*bytes[5];
    FILE *f=fopen("music/test.rmt","wbx");
    if(!f || fwrite(bytes,1,size,f)!=size || fclose(f))fail("module");
    f=fopen("test map.rmtmap","wx");
    if(!f || fprintf(f,"rmt.fastplay=156\nrmt.tuning.fastclock=00\n4000-%04X:0:65000\n4000-%04X:1:99000\n",last,last)<0 || fclose(f))fail("map");
    char uri[4096];
    int len=snprintf(uri,sizeof uri,"file://%s/test%%20map.rmtmap\r\n",home);
    if(len<0 || (size_t)len>=sizeof uri)fail("URI");
    target=wait_title("Sayari Sauti - ASM");
    open_module();
    drop(uri);
    if(v2){
        wait_title("[Map failed. Drop .rmtmap]");
        f=fopen("test map.rmtmap","w");
        if(!f || fprintf(f,"profile=staggered\nrmt.fastplay=131\n4000-%04X:4:65000\n4000-%04X:0:99000\n4000-%04X:2:0\n",
                         last,last,last)<0 || fclose(f))fail("v2 map");
        drop(uri);
        wait_title("[RMT 1/3 PgUp/PgDn] [POKEY staggered F8] [0:00 / 1:05]");
        press(XK_Page_Down);
        wait_title("[RMT 2/3 PgUp/PgDn] [POKEY staggered F8] [0:00 / 1:39]");
        press(XK_F8);
        wait_title("[RMT 2/3 PgUp/PgDn] [POKEY default F8] [0:00 / 1:39]");
        press(XK_space);
        wait_title("[0:01 / 1:39]");
        open_module();
        press(XK_Escape);
        XCloseDisplay(display);
        puts("PASS RMT v2 pending map, retry, selection, playback and reopen");
        return 0;
    }
    wait_title("[RMT 1/2 PgUp/PgDn] [POKEY default F8] [0:00 / 1:05]");
    press(XK_Page_Down);
    wait_title("[RMT 2/2 PgUp/PgDn] [POKEY default F8] [0:00 / 1:39]");
    press(XK_F8);
    wait_title("[RMT 2/2 PgUp/PgDn] [POKEY staggered F8] [0:00 / 1:39]");
    open_browser();
    press(XK_Escape);
    keyboard=target;
    f=fopen("test map.rmtmap","w");
    if(!f || fprintf(f,"profile=default\n4000-%04X:0:27000\ninvalid\n",last)<0 || fclose(f))fail("bad map");
    drop(uri);
    len=snprintf(uri,sizeof uri,"file://%s/tuning.rmtmap\r\n",home);
    if(len<0 || (size_t)len>=sizeof uri)fail("tuning URI");
    f=fopen("tuning.rmtmap","wx");
    if(!f || fprintf(f,"profile=default\nrmt.tuning.dista=00\n4000-%04X:0:27000\n",last)<0 ||
       fclose(f))fail("bad tuning");
    drop(uri);
    press(XK_Page_Up);
    wait_title("[RMT 1/2 PgUp/PgDn] [POKEY staggered F8] [0:00 / 1:05]");
    press(XK_space);
    wait_title("[0:01 / 1:05]");
    press(XK_space);
    wait_title("[0:00 / 1:05]");
    open_module();
    press(XK_Escape);
    XCloseDisplay(display);
    printf("PASS RMT %s X11 browser, Xdnd, profiles, invalid map, playback and reopen\n",
           legacy?"v0 stereo with names":"v1 mono");
    return 0;
}
