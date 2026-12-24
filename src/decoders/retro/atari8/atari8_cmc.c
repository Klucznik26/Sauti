/* Order list, tempo and song control; see docs/ATARI8_CMC_FORMAT.md. */
#include "atari8_cmc_kernel.h"
#include <string.h>

enum { TEMPO=0x13, BLOCK=0x94, ENVELOPES=0x130, ORDER=0x200, COLUMN=85, MINIMUM=0x300, STEREO_MINIMUM=0x400,
    TWICE_MONO=748, TWICE_STEREO=2542 };        /* cycles between two passes of one call, median */

static bool separator(uint8_t x) { return x==0x8fu || x==0xefu; }
static uint8_t order(const Atari8CmcPlayer *p,unsigned column,unsigned row)
{
    return p->memory[(p->address+ORDER+(column>=3u ? 0x100u : 0u)+COLUMN*(column%3u)+row)&0xffffu];
}

Atari8CmcResult atari8_cmc_file(const uint8_t *data,size_t size,const uint8_t **module,size_t *module_size,uint16_t *address)
{
    unsigned start,end;
    if (!data || !module || !module_size || !address || size<6 || data[0]!=0xffu || data[1]!=0xffu) return ATARI8_CMC_BAD_FORMAT;
    start=data[2]|(unsigned)data[3]<<8; end=data[4]|(unsigned)data[5]<<8;
    if (end<start || end-start+1u<MINIMUM || size-6u<end-start+1u) return ATARI8_CMC_BAD_FORMAT;
    *module=data+6; *module_size=end-start+1u; *address=(uint16_t)start; return ATARI8_CMC_OK;
}

typedef enum { ORDER_ROW, ORDER_PAUSE, ORDER_END } OrderResult;

/* Extended command of the stereo player. True: the song pauses here. */
static bool extended(Atari8CmcPlayer *p,uint8_t command,uint8_t b,uint8_t c)
{
    switch ((command>>4)&7u) {
    case 0:
        if (b<0x80u) { p->level[0]=b&15u; p->level[1]=(c<0x80u ? c : b)&15u; }
        break;
    case 1:
        if (p->pause_seconds<0) {
            if (b>=0x80u) break;
            p->pause_frames=(uint8_t)(b+1u); p->pause_seconds=(int16_t)((c<0x80u ? c : 0)+1); return true;
        }
        if (--p->pause_frames) return true;
        p->pause_frames=50;
        if (--p->pause_seconds) return true;
        p->pause_seconds=-1; break;
    case 2:
        if (b<0x80u) p->twice=b&1u;
        break;
    default: p->broken=true;
    }
    return false;
}

static OrderResult next_row(Atari8CmcPlayer *p)
{
    unsigned channels=p->variant==ATARI8_CMC_STEREO ? 6 : 3,start=p->row,y=start;
    for (unsigned guard=0;guard<65536u;++guard) {
        uint8_t v[6]; bool empty=false; unsigned next=255;
        while (y==p->loop_end && p->loop_count) {
            if (--p->loop_count) y=p->loop_start;
            p->row=(uint8_t)y;
        }
        if (y>=COLUMN) break;
        for (unsigned i=0;i<channels;++i) { v[i]=order(p,i,y); empty=empty || v[i]==0xfeu; }
        if (empty) {
            if (++y==start) break;
            p->row=(uint8_t)y; continue;
        }
        for (unsigned i=0;i<channels;++i) p->voice[i].pattern=v[i];
        if (v[0]<0x80u || v[0]==0xffu) { p->row=(uint8_t)y; return ORDER_ROW; }
        if (!(v[0]&8u)) {                               /* the editors write $x8-$xF for plain commands, also in mono */
            if (extended(p,v[0],v[1],v[2])) return ORDER_PAUSE;
            if (p->broken) break;
            next=y+1u;
        } else switch ((v[0]>>4)&7u) {
            case 0: for (unsigned i=0;i<channels;++i) p->voice[i].state=0x80; p->stopped=true; break;
            case 1: if (v[1]<0x80u) next=v[1]; break;
            case 2: if (v[1]<0x80u) next=(y-v[1])&255u; break;
            case 3: if (v[1]<0x80u) next=(y+v[1])&255u; break;
            case 4: if (v[1]<0x80u) { p->tempo=p->count=v[1]; next=y+1u; } break;
            case 5:
                if (v[1]<0x80u && v[2]<0x80u) {
                    p->loop_count=v[2]; p->loop_start=(uint8_t)(y+1u); p->loop_end=(uint8_t)(y+1u+v[1]); next=y+1u;
                }
                break;
            case 6: next=y; while (next && !separator(order(p,0,next-1u))) --next; break;
            default: break;
        }
        y=next;
        if (y>=COLUMN || y==start) break;
        p->row=(uint8_t)y;
    }
    p->row=(uint8_t)start; return ORDER_END;
}

/* State at the entry of a song; the module is already in memory. */
static void start(Atari8CmcPlayer *p,unsigned row)
{
    memset(p->voice,0,sizeof p->voice); memset(p->registers,0,sizeof p->registers);
    p->tempo=p->memory[(p->address+TEMPO)&0xffffu]; p->row=(uint8_t)row; p->line=0;
    p->loop_start=p->loop_end=255; p->loop_count=0;
    p->level[0]=p->level[1]=15; p->twice=p->pause_frames=0; p->pause_seconds=-1;
    p->stopped=p->broken=p->row_started=false;
    for (unsigned i=0;i<6;++i) { p->voice[i].pattern=0x40; p->voice[i].step=255; }
    /* A tempo command before the entry point also applies to this song. */
    for (int i=(int)row;i>=0 && !separator(order(p,0,(unsigned)i));--i)
        if (order(p,0,(unsigned)i)==0xcfu) {
            uint8_t tempo=order(p,1,(unsigned)i);
            if (tempo<0x80u) p->tempo=tempo;
            break;
        }
    p->count=p->tempo;
}

/* Go to a song: the first row, or any row after a stop or a return command,
 * from which the order list leads to patterns. Rows after the last pattern or
 * command are unused space, not a song. Returns the songs passed. */
static unsigned find_song(Atari8CmcPlayer *p,unsigned wanted,bool *found)
{
    unsigned songs=0,last=COLUMN; bool entry=true;
    *found=false;
    while (last--) {
        uint8_t a=order(p,0,last);
        if (a<0x40u || order(p,1,last)<0x40u || order(p,2,last)<0x40u || (a>=0x80u && a<0xfeu && !separator(a))) break;
    }
    for (unsigned row=0;row<COLUMN && row<last+1u;++row) {
        if (entry) {
            start(p,row);
            if (next_row(p)!=ORDER_END && songs++==wanted) { start(p,row); *found=true; return songs; }
        }
        entry=separator(order(p,0,row));
    }
    return songs;
}

unsigned atari8_cmc_songs(const Atari8CmcPlayer *player,Atari8CmcPlayer *work)
{
    bool found;
    if (!player || !work) return 0;
    *work=*player; return find_song(work,COLUMN,&found);
}

Atari8CmcResult atari8_cmc_open(Atari8CmcPlayer *p,const uint8_t *module,size_t size,uint16_t address,
    Atari8CmcVariant variant,unsigned song,const Atari8CmcPitch *pitch)
{
    bool found;
    if (!p || !module || !pitch || variant>ATARI8_CMC_STEREO) return ATARI8_CMC_BAD_FORMAT;
    if (size<(variant==ATARI8_CMC_STEREO ? STEREO_MINIMUM : MINIMUM) || size>65536u-address) return ATARI8_CMC_BAD_FORMAT;
    memset(p,0,sizeof(*p));
    memcpy(p->memory+address,module,size);
    p->address=address; p->variant=variant; p->pitch=pitch;
    p->rows=variant==ATARI8_CMC_THREE_FOUR ? 48 : 64;
    find_song(p,song,&found);
    return found ? ATARI8_CMC_OK : ATARI8_CMC_OUT_OF_RANGE;
}

bool atari8_cmc_tick(Atari8CmcPlayer *p)
{
    unsigned channels,sides;
    if (!p) return false;
    p->row_started=false;
    channels=p->variant==ATARI8_CMC_STEREO ? 6 : 3; sides=channels/3u;
    if (!p->stopped) {
        bool paused=false;
        if (p->count==p->tempo) {
            if (!p->line) {
                OrderResult result;
                for (unsigned i=0;i<channels;++i) { if (p->voice[i].state<0x80u) p->voice[i].state=0; p->voice[i].position=0; }
                result=next_row(p);
                if (result==ORDER_END) return p->stopped;  /* the stop command skips one call */
                paused=result==ORDER_PAUSE; p->row_started=!paused;
            }
            if (!paused) {
                for (unsigned i=channels;i-->0;) sauti_cmc_row(p->voice+i,p->memory,p->address,p->pitch);
                if (++p->line==p->rows) p->line=0;
            }
        }
        if (!paused && !--p->count) { p->count=p->tempo; if (!p->line) ++p->row; }
    }
    for (unsigned pass=0;pass<=p->twice;++pass) {
        if (pass) memcpy(p->first,p->registers,sizeof p->first);
        for (unsigned i=0;i<sides;++i)
            sauti_cmc_chip(p->voice+3u*i,p->memory+p->address+ENVELOPES,p->level[i],p->registers+9u*i);
    }
    return true;
}

unsigned atari8_cmc_writes(const Atari8CmcPlayer *p)
{ return (p->variant==ATARI8_CMC_STEREO ? 18u : 9u)*(p->twice+1u); }

/* Measured on the original players and scaled by 114/105, because memory
 * refresh takes 9 cycles of every line. */
uint32_t atari8_cmc_write(const Atari8CmcPlayer *p,unsigned index,uint8_t *reg,uint8_t *value)
{
    static const uint8_t order[9]={6,7,4,5,2,3,0,1,8};
    static const uint16_t mono[9]={0,34,84,113,163,192,242,271,296};
    static const uint16_t stereo[18]={0,23,90,112,176,198,262,283,307,388,410,478,499,564,585,649,671,695};
    bool two=p->variant==ATARI8_CMC_STEREO;
    unsigned size=two ? 18u : 9u,pass=index/size;
    index%=size;
    *reg=(uint8_t)(order[index%9u]+9u*(index/9u));
    *value=p->twice && !pass ? p->first[*reg] : p->registers[*reg];
    return (two ? stereo[index] : mono[index])+pass*(two ? TWICE_STEREO : TWICE_MONO);
}

bool atari8_cmc_length(const Atari8CmcPlayer *player,Atari8CmcPlayer *work,uint32_t limit,uint32_t *calls,uint32_t *loop)
{
    enum { ROWS=2048, KEY=8, FADE=15*256 };          /* longest possible fade out */
    uint8_t seen[ROWS][KEY]; uint32_t start[ROWS],stop=0; unsigned rows=0;
    if (!player || !work || !calls || !loop) return false;
    *work=*player;
    for (uint32_t i=0;i<limit;++i) {
        unsigned channels=work->variant==ATARI8_CMC_STEREO ? 6 : 3,silent=0;
        if (!atari8_cmc_tick(work)) { *calls=i; *loop=0; return true; }
        if (work->row_started) {
            uint8_t repeat=work->loop_count,key[KEY]={work->row,work->tempo,
                repeat ? work->loop_start : 0,repeat ? work->loop_end : 0,repeat,
                work->level[0],work->level[1],work->twice};
            for (unsigned k=0;k<rows;++k) if (!memcmp(seen[k],key,KEY)) { *calls=i; *loop=i-start[k]; return true; }
            if (rows==ROWS) return false;
            memcpy(seen[rows],key,KEY); start[rows++]=i;
        }
        for (unsigned k=0;k<channels;++k) silent+=!work->voice[k].volume;
        if (work->stopped) {                            /* sounds without decay never end */
            if (!stop) stop=i+1u;
            if (silent==channels || i+1u-stop>FADE) { *calls=silent==channels ? i+1u : stop; *loop=0; return true; }
        }
    }
    return false;
}
