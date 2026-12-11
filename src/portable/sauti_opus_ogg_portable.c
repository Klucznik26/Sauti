/* C equivalent of sauti_opus_ogg.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_decoder.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define O_MAX_PKT 2000000u
#define O_MAX_LINKS 256
#define O_MAX_PKT_BYTES (1275u * 255u + 4096u)

typedef struct {
    size_t off;
    uint32_t len;
    int64_t granule;
    int has_g;
    uint32_t hole;
    uint64_t start;
    uint32_t dur;
} Pkt;
typedef struct {
    size_t pkt0, npkt;
    int channels, family, streams, coupled;
    uint8_t map[255];
    uint32_t preskip, input_rate;
    int32_t gain_q8;
    int missing_eos, holes;
    uint64_t total, dur_total;
    int64_t gp_start;
    char *vendor;
    char **cmt;
    int ncmt;
    uint32_t bitrate;
    int has_silk;
} Link;
typedef struct {
    const maktabasauti_host_t *host;
    uint8_t *file;
    size_t file_n;
    uint8_t *blob;
    size_t blob_n, blob_cap;
    Pkt *pkts;
    size_t pkt_n, pkt_cap;
    Link links[O_MAX_LINKS];
    int nlinks, link;
    SautiOpusMem mem;
    SautiOpusDecoder *dec;
    unsigned dec_channels;
    size_t pkt_i;
    uint64_t out_pos, skip_left;
    float *pcm;
    size_t pcm_n, pcm_i;
    float gain;
    maktabasauti_result_t pend;
    const char *err;
    SautiOpusDecoder **decs;
    float *pcm_ms;
    unsigned nstreams;
    unsigned fec_used;
    maktabasauti_reader_t *rd;
    int live, pull_eof;
    size_t demux_pos;
    int dx_expect_bos, dx_acc, dx_skipping;
    uint32_t dx_serial, dx_seq;
    int dx_nign;
    uint32_t dx_ign[16];
    size_t dx_acc_off, dx_acc_len;
    int dx_cut, dx_link;
    size_t file_cap;
    int downmix;
} Opus;

uint32_t sauti_opus_ogg_crc_update_asm(uint32_t crc, const uint8_t *p, size_t n){
    size_t i;
    int b;
    for(i=0;i<n;i++){
        crc^=(uint32_t)p[i]<<24;
        for(b=0;b<8;b++)crc=(crc&0x80000000u)?((crc<<1)^0x04C11DB7u):(crc<<1);
    }
    return crc;
}

int sauti_opus_ogg_crc_ok_asm(const uint8_t *page,size_t n,uint32_t stored){
    uint8_t z[4]={0,0,0,0};
    uint32_t c;
    if(n<26)return 0;
    c=sauti_opus_ogg_crc_update_asm(0,page,22);
    c=sauti_opus_ogg_crc_update_asm(c,z,4);
    c=sauti_opus_ogg_crc_update_asm(c,page+26,n-26);
    return c==stored;
}

int sauti_opus_ogg_is_head_asm(const uint8_t *p,size_t n){
    return n>=19&&p&&memcmp(p,"OpusHead",8)==0;
}

int sauti_opus_ogg_page_is_ident_asm(const uint8_t *pg,uint32_t segs,size_t body_at){
    uint32_t k,first=0;
    for(k=0;k<segs;k++){first+=pg[27+k];if(pg[27+k]<255u)break;}
    return sauti_opus_ogg_is_head_asm(pg+body_at,first);
}

int32_t sauti_opus_ogg_probe_asm(const uint8_t *prefix,size_t n){
    size_t segs,body;
    if(!prefix||n<27)return 0;
    if(memcmp(prefix,"OggS",4)!=0||prefix[4]!=0)return 0;
    segs=prefix[26];
    if(segs<1||n<27u+segs)return 0;
    body=27u+segs;
    if(n<body+19u)return 0;
    if(memcmp(prefix+body,"OpusHead",8)==0)return 90;
    return 0;
}

float sauti_opus_ogg_gain_of_asm(int32_t q){
    double g=1.0;
    if(q){
        double e=(double)q/5120.0*2.302585092994046;
        double term=1.0,sum=1.0;
        int k;
        for(k=1;k<40;k++){term*=e/(double)k;sum+=term;}
        g=sum;
    }
    return (float)g;
}

void sauti_opus_ogg_apply_gain_asm(float *pcm,size_t n,float gain){
    size_t i;
    if(gain==1.0f)return;
    for(i=0;i<n;i++)pcm[i]*=gain;
}

static maktabasauti_result_t oerr(Opus *o,maktabasauti_result_t r,const char *m){
    o->err=m;
    return r;
}

static int blob_add(Opus *o,const uint8_t *p,size_t n){
    const maktabasauti_host_t *h=o->host;
    if(o->blob_n+n<o->blob_n)return -1;
    if(o->blob_n+n>o->blob_cap){
        size_t nc=o->blob_cap?o->blob_cap:4096u;
        uint8_t *nb;
        while(nc<o->blob_n+n){
            if(nc>(SIZE_MAX/2u))return -1;
            nc*=2u;
        }
        nb=o->blob?(uint8_t*)h->realloc(h->user,o->blob,nc):(uint8_t*)h->alloc(h->user,nc);
        if(!nb)return -1;
        o->blob=nb;
        o->blob_cap=nc;
    }
    if(n)memcpy(o->blob+o->blob_n,p,n);
    o->blob_n+=n;
    return 0;
}

static int add_pkt(Opus *o,size_t off,size_t len){
    const maktabasauti_host_t *h=o->host;
    if(o->pkt_n>=O_MAX_PKT||len>O_MAX_PKT_BYTES)return -2;
    if(o->pkt_n==o->pkt_cap){
        size_t nc=o->pkt_cap?o->pkt_cap*2u:64u;
        Pkt *nb=o->pkts?(Pkt*)h->realloc(h->user,o->pkts,nc*sizeof(Pkt)):(Pkt*)h->alloc(h->user,nc*sizeof(Pkt));
        if(!nb)return -1;
        o->pkts=nb;
        o->pkt_cap=nc;
    }
    memset(&o->pkts[o->pkt_n],0,sizeof(Pkt));
    o->pkts[o->pkt_n].off=off;
    o->pkts[o->pkt_n].len=(uint32_t)len;
    o->pkt_n++;
    return 0;
}

static void dx_save(Opus *o,size_t pos,int link,int expect_bos,int acc,int skipping,uint32_t serial,uint32_t seq,int nign,const uint32_t *ign,size_t acc_off,size_t acc_len,int cut){
    o->demux_pos=pos;
    o->dx_link=link;
    o->dx_expect_bos=expect_bos;
    o->dx_acc=acc;
    o->dx_skipping=skipping;
    o->dx_serial=serial;
    o->dx_seq=seq;
    o->dx_nign=nign;
    if(ign&&nign>0)memcpy(o->dx_ign,ign,(size_t)nign*sizeof(uint32_t));
    o->dx_acc_off=acc_off;
    o->dx_acc_len=acc_len;
    o->dx_cut=cut;
}

/* Live streams drop demuxed Ogg bytes and consumed packet payloads so file/blob
 * stay O(page) instead of growing with the whole input. Packet metadata is kept
 * (len=0) so parse_link can still walk granules. */
static void trim_live(Opus *o){
    size_t i,keep,min_off,n;
    if(!o->live)return;
    if(o->demux_pos){
        size_t pos=o->demux_pos;
        if(pos>o->file_n)pos=o->file_n;
        n=o->file_n-pos;
        if(pos&&o->file){
            if(n)memmove(o->file,o->file+pos,n);
            o->file_n=n;
            o->demux_pos=0;
        }
    }
    keep=o->pkt_i;
    min_off=o->blob_n;
    if(o->dx_acc&&o->dx_acc_len&&o->dx_acc_off<min_off)min_off=o->dx_acc_off;
    for(i=keep;i<o->pkt_n;i++){
        if(o->pkts[i].len&&o->pkts[i].off<min_off)min_off=o->pkts[i].off;
    }
    if(min_off>=o->blob_n){
        o->blob_n=0;
        if(o->dx_acc)o->dx_acc_off=0;
    }else if(min_off>0&&o->blob){
        n=o->blob_n-min_off;
        if(n)memmove(o->blob,o->blob+min_off,n);
        o->blob_n=n;
        if(o->dx_acc)o->dx_acc_off-=min_off;
        for(i=keep;i<o->pkt_n;i++){
            if(o->pkts[i].off>=min_off)o->pkts[i].off-=min_off;
        }
    }
    for(i=0;i<keep&&i<o->pkt_n;i++){
        o->pkts[i].off=0;
        o->pkts[i].len=0;
    }
    /* Keep OpusHead/OpusTags at pkt0/pkt0+1 and the last consumed has_g
     * (granule anchor) plus the current incomplete page so hole accounting
     * still sees a full page. */
    if(o->nlinks>=1&&o->pkts){
        Link *L=&o->links[o->link];
        size_t audio0=L->pkt0+2u;
        if(o->pkt_i>audio0){
            size_t keep_from=audio0, j, drop, rest, old_i=o->pkt_i;
            int li;
            for(j=audio0;j<o->pkt_i;j++){
                if(o->pkts[j].has_g)keep_from=j;
            }
            if(keep_from>audio0){
                drop=keep_from-audio0;
                rest=o->pkt_n-keep_from;
                if(rest)memmove(o->pkts+audio0,o->pkts+keep_from,rest*sizeof(Pkt));
                o->pkt_n=audio0+rest;
                L->npkt=o->pkt_n-L->pkt0;
                o->pkt_i=old_i-drop;
                for(li=o->link+1;li<o->nlinks;li++){
                    if(o->links[li].pkt0>=keep_from)o->links[li].pkt0-=drop;
                }
            }
        }
    }
}

maktabasauti_result_t sauti_opus_ogg_demux_asm(Opus *o){
    size_t pos=o->demux_pos;
    int link=o->dx_link,expect_bos=o->dx_expect_bos,acc=o->dx_acc,skipping=o->dx_skipping;
    size_t acc_off=o->dx_acc_off,acc_len=o->dx_acc_len;
    uint32_t serial=o->dx_serial,seq=o->dx_seq,ign[16];
    int nign=o->dx_nign,cut=o->dx_cut;
    if(nign>0)memcpy(ign,o->dx_ign,(size_t)nign*sizeof(uint32_t));
    if(o->file_n<4){
        if(o->live&&!o->pull_eof){dx_save(o,pos,link,expect_bos,acc,skipping,serial,seq,nign,ign,acc_off,acc_len,cut);trim_live(o);return MAKTABASAUTI_OK;}
        return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FORMAT,"to nie Ogg");
    }
    if(pos==0&&memcmp(o->file,"OggS",4)!=0)return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FORMAT,"to nie Ogg");
    while(pos+27<=o->file_n){
        const uint8_t *pg=o->file+pos;
        uint32_t segs,body=0,k,stored,ser,pseq;
        size_t header,page_n;
        int flags,finished=-1,i,foreign=0;
        int64_t granule;
        if(memcmp(pg,"OggS",4)!=0||pg[4]!=0){
            size_t q=pos+1;
            while(q+4<=o->file_n&&memcmp(o->file+q,"OggS",4)!=0)q++;
            if(q+4>o->file_n){
                if(o->live&&!o->pull_eof){dx_save(o,pos,link,expect_bos,acc,skipping,serial,seq,nign,ign,acc_off,acc_len,cut);trim_live(o);return MAKTABASAUTI_OK;}
                if(link>=0&&!expect_bos){acc=0;skipping=0;o->links[link].holes=1;}
                break;
            }
            if(link>=0&&!expect_bos){acc=0;skipping=0;o->links[link].holes=1;}
            pos=q;
            continue;
        }
        flags=pg[5];
        granule=(int64_t)((uint64_t)pg[6]|((uint64_t)pg[7]<<8)|((uint64_t)pg[8]<<16)|((uint64_t)pg[9]<<24)
            |((uint64_t)pg[10]<<32)|((uint64_t)pg[11]<<40)|((uint64_t)pg[12]<<48)|((uint64_t)pg[13]<<56));
        segs=pg[26];
        header=27u+segs;
        if(pos+header>o->file_n){
            if(o->live&&!o->pull_eof){dx_save(o,pos,link,expect_bos,acc,skipping,serial,seq,nign,ign,acc_off,acc_len,cut);trim_live(o);return MAKTABASAUTI_OK;}
            cut=1;break;
        }
        for(k=0;k<segs;k++)body+=pg[27+k];
        page_n=header+body;
        if(pos+page_n>o->file_n){
            if(o->live&&!o->pull_eof){dx_save(o,pos,link,expect_bos,acc,skipping,serial,seq,nign,ign,acc_off,acc_len,cut);trim_live(o);return MAKTABASAUTI_OK;}
            if(link>=0&&!expect_bos)o->links[link].holes=1;
            cut=1;
            break;
        }
        stored=(uint32_t)pg[22]|((uint32_t)pg[23]<<8)|((uint32_t)pg[24]<<16)|((uint32_t)pg[25]<<24);
        if(!sauti_opus_ogg_crc_ok_asm(pg,page_n,stored)){
            if(link>=0&&!expect_bos){acc=0;skipping=0;o->links[link].holes=1;}
            pos+=1;
            continue;
        }
        ser=(uint32_t)pg[14]|((uint32_t)pg[15]<<8)|((uint32_t)pg[16]<<16)|((uint32_t)pg[17]<<24);
        pseq=(uint32_t)pg[18]|((uint32_t)pg[19]<<8)|((uint32_t)pg[20]<<16)|((uint32_t)pg[21]<<24);
        for(i=0;i<nign;i++)if(ign[i]==ser)foreign=1;
        if(!foreign){
            if(flags&2){
                if(!expect_bos||(flags&1)||!sauti_opus_ogg_page_is_ident_asm(pg,segs,header)){
                    if(nign<16)ign[nign++]=ser;
                    foreign=1;
                }
            }else if(expect_bos||ser!=serial)foreign=1;
        }
        if(foreign){pos+=page_n;continue;}
        if(expect_bos){
            if(link+1>=O_MAX_LINKS)return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"za duzo linkow");
            link++;
            o->links[link].pkt0=o->pkt_n;
            serial=ser;
            seq=pseq;
            expect_bos=0;
            acc=0;
            skipping=0;
        }else if(pseq!=seq){
            o->links[link].holes=1;
            acc=0;
            skipping=1;
            seq=pseq;
        }
        seq++;
        if(flags&1){
            if(!acc)skipping=1;
        }else{
            if(acc)acc=0;
            skipping=0;
        }
        {
            size_t data=pos+header;
            for(k=0;k<segs;k++){
                uint32_t Lseg=pg[27+k];
                if(skipping){
                    data+=Lseg;
                    if(Lseg<255u)skipping=0;
                    continue;
                }
                if(!acc){acc_off=o->blob_n;acc_len=0;acc=1;}
                if(acc_len>O_MAX_PKT_BYTES-Lseg)return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"pakiet ponad limit");
                if(blob_add(o,o->file+data,Lseg))return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
                acc_len+=Lseg;
                data+=Lseg;
                if(Lseg<255u){
                    int ar=add_pkt(o,acc_off,acc_len);
                    if(ar==-2)return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"za duzo pakietow");
                    if(ar)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
                    finished=(int)o->pkt_n-1;
                    acc=0;
                }
            }
        }
        if(finished>=0&&granule!=-1){
            o->pkts[finished].has_g=1;
            o->pkts[finished].granule=granule;
        }
        if(flags&4){
            o->links[link].npkt=o->pkt_n-o->links[link].pkt0;
            o->links[link].missing_eos=0;
            expect_bos=1;
            acc=0;
            skipping=0;
        }
        pos+=page_n;
    }
    dx_save(o,pos,link,expect_bos,acc,skipping,serial,seq,nign,ign,acc_off,acc_len,cut);
    if(link<0){
        if(o->live&&!o->pull_eof){trim_live(o);return MAKTABASAUTI_OK;}
        return cut||o->file_n<27u?oerr(o,MAKTABASAUTI_E_TRUNCATED,"urwana strona"):oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FORMAT,"brak strumienia Opus");
    }
    if(!expect_bos){
        o->links[link].npkt=o->pkt_n-o->links[link].pkt0;
        o->links[link].missing_eos=1;
    }
    o->nlinks=link+1;
    if(o->live)trim_live(o);
    return MAKTABASAUTI_OK;
}

unsigned sauti_opus_packet_samples_asm(const uint8_t *data,size_t len);
int sauti_opus_packet_parse_asm(const uint8_t *data,size_t len,int self_delimited,SautiOpusPacket *out);

static char *dup_n(Opus *o,const uint8_t *s,size_t n){
    char *d=(char*)o->host->alloc(o->host->user,n+1u);
    if(!d)return NULL;
    memcpy(d,s,n);
    d[n]=0;
    return d;
}

static maktabasauti_result_t parse_tags(Opus *o,Link *L,const uint8_t *p,size_t n){
    size_t pos=8;
    uint32_t vlen,count,i;
    if(n<16||memcmp(p,"OpusTags",8)!=0)return MAKTABASAUTI_OK;
    vlen=(uint32_t)p[pos]|((uint32_t)p[pos+1]<<8)|((uint32_t)p[pos+2]<<16)|((uint32_t)p[pos+3]<<24);
    pos+=4;
    if(vlen>n-pos)return MAKTABASAUTI_OK;
    L->vendor=dup_n(o,p+pos,vlen);
    if(!L->vendor)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
    pos+=vlen;
    if(n-pos<4)return MAKTABASAUTI_OK;
    count=(uint32_t)p[pos]|((uint32_t)p[pos+1]<<8)|((uint32_t)p[pos+2]<<16)|((uint32_t)p[pos+3]<<24);
    pos+=4;
    if(count>4096u)count=4096u;
    if(count){
        L->cmt=(char**)o->host->alloc(o->host->user,sizeof(char*)*count);
        if(!L->cmt)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
        memset(L->cmt,0,sizeof(char*)*count);
    }
    for(i=0;i<count;i++){
        uint32_t l;
        if(n-pos<4)break;
        l=(uint32_t)p[pos]|((uint32_t)p[pos+1]<<8)|((uint32_t)p[pos+2]<<16)|((uint32_t)p[pos+3]<<24);
        pos+=4;
        if(l>n-pos)break;
        if(l<256u*1024u){
            L->cmt[L->ncmt]=dup_n(o,p+pos,l);
            if(!L->cmt[L->ncmt])return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
            L->ncmt++;
        }
        pos+=l;
    }
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_ogg_parse_link_asm(Opus *o,int idx){
    Link *L=&o->links[idx];
    const Pkt *hp;
    const uint8_t *h;
    size_t i;
    uint64_t pos=0;
    int64_t last_g=-1,first_g=-1;
    uint64_t first_g_pos=0;
    uint64_t bytes=0;
    if(L->npkt<2)return oerr(o,MAKTABASAUTI_E_TRUNCATED,"brak naglowkow Opus");
    if(L->channels)goto duration;
    hp=&o->pkts[L->pkt0];
    h=o->blob+hp->off;
    if(!sauti_opus_ogg_is_head_asm(h,hp->len))return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FORMAT,"brak OpusHead");
    if((h[8]>>4)!=0)return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"wersja OpusHead");
    L->channels=h[9];
    L->preskip=(uint32_t)h[10]|((uint32_t)h[11]<<8);
    L->input_rate=(uint32_t)h[12]|((uint32_t)h[13]<<8)|((uint32_t)h[14]<<16)|((uint32_t)h[15]<<24);
    L->gain_q8=(int16_t)((uint32_t)h[16]|((uint32_t)h[17]<<8));
    L->family=h[18];
    if(L->channels<1)return oerr(o,MAKTABASAUTI_E_CORRUPT_DATA,"zero kanalow");
    if(L->family==0){
        if(L->channels>2)return oerr(o,MAKTABASAUTI_E_CORRUPT_DATA,"rodzina 0: najwyzej 2 kanaly");
        L->streams=1;
        L->coupled=L->channels==2;
        L->map[0]=0;
        L->map[1]=1;
    }else if(L->family==1||L->family==255){
        int mi,nch=L->channels,nb;
        if(L->family==1&&nch>8)return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"odwzorowanie kanalow rodziny 1/255");
        if(hp->len<(size_t)(21+nch))return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FORMAT,"brak OpusHead");
        L->streams=h[19];
        L->coupled=h[20];
        memcpy(L->map,h+21,(size_t)nch);
        if(L->streams<1||L->coupled>L->streams||L->streams+L->coupled>255)
            return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"odwzorowanie kanalow rodziny 1/255");
        nb=L->streams+L->coupled;
        for(mi=0;mi<nch;mi++){
            if(L->map[mi]==255)continue;
            if(L->map[mi]>=(unsigned)nb)
                return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"odwzorowanie kanalow rodziny 1/255");
        }
    }else{
        return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"odwzorowanie kanalow rodziny 1/255");
    }
    if(parse_tags(o,L,o->blob+o->pkts[L->pkt0+1].off,o->pkts[L->pkt0+1].len)!=MAKTABASAUTI_OK)return MAKTABASAUTI_E_NO_MEMORY;
duration:
    if(o->live){
        size_t a=L->pkt0+2u;
        if(a<L->pkt0+(size_t)L->npkt&&o->pkts[a].dur)pos=o->pkts[a].start;
        else if(L->dur_total)pos=L->dur_total;
    }
    for(i=L->pkt0+2;i<L->pkt0+L->npkt;i++){
        Pkt *p=&o->pkts[i];
        unsigned d=0;
        int silk=0,s,n_out=-1;
        const uint8_t *q;
        size_t rem;
        if(!p->len||(o->live&&(p->dur||p->hole))){
            pos=p->start+(uint64_t)p->hole+(uint64_t)p->dur;
            if(p->has_g){
                if(first_g<0){first_g=p->granule;first_g_pos=pos;}
                last_g=p->granule;
            }
            continue;
        }
        q=o->blob+p->off;
        rem=p->len;
        for(s=0;s<L->streams;s++){
            SautiOpusPacket pk;
            int n,self=s<L->streams-1;
            if(!sauti_opus_packet_parse_asm(q,rem,self,&pk)){n_out=-1;break;}
            n=pk.frames*pk.frame_samples;
            if(n_out<0)n_out=n;
            else if(n!=n_out){n_out=-1;break;}
            if((pk.toc>>3)<16)silk=1;
            if(pk.consumed>rem){n_out=-1;break;}
            q+=pk.consumed;
            rem-=pk.consumed;
        }
        d=n_out<0?0u:(unsigned)n_out;
        p->dur=d;
        p->hole=0;
        if(silk)L->has_silk=1;
        p->start=pos;
        pos+=d;
        bytes+=p->len;
        if(p->has_g){
            if(first_g<0){first_g=p->granule;first_g_pos=pos;}
            last_g=p->granule;
        }
    }
    L->dur_total=pos;
    L->gp_start=0;
    if(first_g>=0&&(uint64_t)first_g>=first_g_pos&&(uint64_t)first_g-first_g_pos>0)L->gp_start=first_g-(int64_t)first_g_pos;
    {
        uint64_t avail=pos>L->preskip?pos-L->preskip:0;
        uint64_t total=avail;
        if(last_g>=0){
            int64_t t=last_g-L->gp_start-(int64_t)L->preskip;
            if(t<0)t=0;
            if((uint64_t)t<avail)total=(uint64_t)t;
        }
        L->total=total;
    }
    if(o->live&&L->missing_eos&&!o->pull_eof)L->total=MAKTABASAUTI_UNKNOWN_LENGTH;
    L->bitrate=(L->total&&L->total!=MAKTABASAUTI_UNKNOWN_LENGTH)?(uint32_t)((bytes*8u*48000u)/(L->dur_total?L->dur_total:1u)):0;
    if(L->holes){
        int64_t last_end=L->gp_start;
        uint64_t page_dur=0,pos2=0;
        Pkt *page_first=NULL;
        if(o->live){
            size_t a=L->pkt0+2u;
            if(a<L->pkt0+(size_t)L->npkt){
                pos2=o->pkts[a].start;
                last_end=L->gp_start+(int64_t)pos2;
            }
        }
        for(i=L->pkt0+2;i<L->pkt0+L->npkt;i++){
            Pkt *p=&o->pkts[i];
            if(!p->dur)continue;
            if(page_dur==0)page_first=p;
            page_dur+=p->dur;
            if(p->has_g){
                int64_t page_begin=p->granule-(int64_t)page_dur;
                if(page_first&&page_begin>last_end){
                    uint64_t h=(uint64_t)(page_begin-last_end);
                    if(h>0xFFFFFFFFu)h=0xFFFFFFFFu;
                    page_first->hole=(uint32_t)h;
                }
                last_end=p->granule;
                page_dur=0;
                page_first=NULL;
            }
        }
        for(i=L->pkt0+2;i<L->pkt0+L->npkt;i++){
            Pkt *p=&o->pkts[i];
            p->start=pos2;
            pos2+=(uint64_t)p->hole+(uint64_t)p->dur;
        }
        L->dur_total=pos2;
        {
            uint64_t avail=pos2>L->preskip?pos2-L->preskip:0;
            uint64_t total=avail;
            if(last_g>=0){
                int64_t t=last_g-L->gp_start-(int64_t)L->preskip;
                if(t<0)t=0;
                if((uint64_t)t<avail)total=(uint64_t)t;
            }
            L->total=total;
        }
    }
    if(o->live&&L->missing_eos&&!o->pull_eof)L->total=MAKTABASAUTI_UNKNOWN_LENGTH;
    return MAKTABASAUTI_OK;
}

#define O_MAX_FILE_P ((size_t)1<<31)
#define O_PREROLL_CELT_P 24000u
#define O_PREROLL_SILK_P 480000u

int sauti_opus_packet_parse_asm(const uint8_t *data,size_t len,int self_delimited,SautiOpusPacket *out);
SautiOpusDecoder *sauti_opus_decoder_new_asm(unsigned channels,const SautiOpusMem *mem);
void sauti_opus_decoder_free_asm(SautiOpusDecoder *dec);
void sauti_opus_decoder_reset_asm(SautiOpusDecoder *dec);
int sauti_opus_decoder_decode_asm(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm);
int sauti_opus_decoder_decode_fec_asm(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm);
int sauti_opus_decoder_conceal_asm(SautiOpusDecoder *dec,int samples,float *pcm);

maktabasauti_result_t sauti_opus_ogg_load_file_asm(Opus *o,maktabasauti_reader_t *rd){
    const maktabasauti_host_t *h=o->host;
    size_t cap=4096,len=0;
    uint8_t *buf=(uint8_t*)h->alloc(h->user,cap);
    if(!buf)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
    for(;;){
        int64_t n;
        if(len==cap){
            size_t ncap=cap*2u;
            uint8_t *grown;
            if(len>=O_MAX_FILE_P){h->free(h->user,buf);return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"plik ponad limit");}
            grown=(uint8_t*)h->realloc(h->user,buf,ncap);
            if(!grown){h->free(h->user,buf);return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");}
            buf=grown;
            cap=ncap;
        }
        n=h->read(h->user,rd,buf+len,cap-len);
        if(n<0){h->free(h->user,buf);return oerr(o,(maktabasauti_result_t)n,"odczyt");}
        if(n==0)break;
        len+=(size_t)n;
    }
    if(!len){h->free(h->user,buf);return oerr(o,MAKTABASAUTI_E_TRUNCATED,"pusty odczyt");}
    o->file=buf;
    o->file_n=len;
    o->file_cap=cap;
    return MAKTABASAUTI_OK;
}

static int is_live(const maktabasauti_host_t *h,maktabasauti_reader_t *rd){
    uint32_t fl;
    if(!h||h->struct_size<112u||!h->input_flags)return 0;
    fl=h->input_flags(h->user,rd);
    return (fl&MAKTABASAUTI_INPUT_SEEKABLE)==0;
}

static maktabasauti_result_t pull(Opus *o){
    const maktabasauti_host_t *h=o->host;
    uint8_t *buf=o->file;
    size_t cap=o->file_cap,len=o->file_n;
    int64_t n;
    if(o->pull_eof)return MAKTABASAUTI_EOF;
    if(!buf){
        cap=4096;
        buf=(uint8_t*)h->alloc(h->user,cap);
        if(!buf)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
        o->file=buf;
        o->file_cap=cap;
    }
    if(len==cap){
        size_t ncap=cap*2u;
        uint8_t *grown;
        if(len>=O_MAX_FILE_P||ncap<cap)return oerr(o,MAKTABASAUTI_E_UNSUPPORTED_FEATURE,"plik ponad limit");
        grown=(uint8_t*)h->realloc(h->user,buf,ncap);
        if(!grown)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
        o->file=buf=grown;
        o->file_cap=cap=ncap;
    }
    n=h->read(h->user,o->rd,buf+len,cap-len);
    if(n<0){
        if((maktabasauti_result_t)n==MAKTABASAUTI_E_WOULD_BLOCK)return MAKTABASAUTI_E_WOULD_BLOCK;
        return oerr(o,(maktabasauti_result_t)n,"odczyt");
    }
    if(n==0){o->pull_eof=1;return MAKTABASAUTI_EOF;}
    o->file_n=len+(size_t)n;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t live_more(Opus *o){
    maktabasauti_result_t r=pull(o);
    if(r==MAKTABASAUTI_E_WOULD_BLOCK)return r;
    if(r!=MAKTABASAUTI_OK&&r!=MAKTABASAUTI_EOF)return r;
    r=sauti_opus_ogg_demux_asm(o);
    if(r!=MAKTABASAUTI_OK)return r;
    {
        int i;
        for(i=0;i<o->nlinks;i++){
            if(o->links[i].npkt<2)continue;
            r=sauti_opus_ogg_parse_link_asm(o,i);
            if(r!=MAKTABASAUTI_OK)return r;
        }
    }
    return MAKTABASAUTI_OK;
}

static int field_is(const char *field,const char *key);

static int parse_r128_q8(const char *s,int32_t *out){
    int neg=0,digits=0;
    uint32_t v=0;
    if(!s)return 0;
    if(*s=='-'){neg=1;s++;}
    else if(*s=='+')s++;
    for(; *s; s++){
        unsigned d=(unsigned char)*s-'0';
        if(d>9u)return 0;
        digits=1;
        v=v*10u+d;
        if(v>32768u)return 0;
    }
    if(!digits)return 0;
    if(neg){
        *out=-(int32_t)v;
        return 1;
    }
    if(v>32767u)return 0;
    *out=(int32_t)v;
    return 1;
}

/* RFC 7845 §5.2: R128 tags are Q7.8 added to the ID header output gain.
 * Isolated playback uses TRACK; ALBUM is the fallback when TRACK is absent. */
static int32_t r128_extra(const Link *L){
    int32_t track=0,album=0;
    int have_track=0,have_album=0,i;
    for(i=0;i<L->ncmt;i++){
        const char *c=L->cmt[i];
        int32_t v;
        if(!c)continue;
        if(field_is(c,"R128_TRACK_GAIN")){
            const char *eq=c;
            while(*eq&&*eq!='=')eq++;
            if(*eq=='='&&parse_r128_q8(eq+1,&v)&&!have_track){have_track=1;track=v;}
        }else if(field_is(c,"R128_ALBUM_GAIN")){
            const char *eq=c;
            while(*eq&&*eq!='=')eq++;
            if(*eq=='='&&parse_r128_q8(eq+1,&v)&&!have_album){have_album=1;album=v;}
        }
    }
    if(have_track)return track;
    if(have_album)return album;
    return 0;
}

void sauti_opus_ogg_rewind_asm(Opus *o,size_t first_pkt,uint64_t skip){
    Link *L=&o->links[o->link];
    if(o->decs){
        unsigned i;
        for(i=0;i<o->nstreams;i++)if(o->decs[i])sauti_opus_decoder_reset_asm(o->decs[i]);
    }else if(o->dec)sauti_opus_decoder_reset_asm(o->dec);
    o->pkt_i=first_pkt;
    o->skip_left=skip;
    o->pcm_n=o->pcm_i=0;
    o->pend=MAKTABASAUTI_OK;
    o->fec_used=0;
    o->gain=sauti_opus_ogg_gain_of_asm(L->gain_q8+r128_extra(L));
}

maktabasauti_result_t sauti_opus_ogg_setup_link_asm(Opus *o){
    Link *L=&o->links[o->link];
    unsigned sig=((unsigned)L->streams<<16)|(unsigned)L->coupled;
    int s;
    if(!o->decs||o->dec_channels!=sig){
        if(o->decs){
            unsigned i;
            for(i=0;i<o->nstreams;i++)if(o->decs[i])sauti_opus_decoder_free_asm(o->decs[i]);
            o->host->free(o->host->user,o->decs);
            o->decs=NULL;
            o->dec=NULL;
        }
        if(L->streams<1)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
        o->nstreams=(unsigned)L->streams;
        o->decs=(SautiOpusDecoder**)o->host->alloc(o->host->user,sizeof(SautiOpusDecoder*)*(size_t)L->streams);
        if(!o->decs)return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
        memset(o->decs,0,sizeof(SautiOpusDecoder*)*(size_t)L->streams);
        for(s=0;s<L->streams;s++){
            o->decs[s]=sauti_opus_decoder_new_asm(s<L->coupled?2u:1u,&o->mem);
            if(!o->decs[s])return oerr(o,MAKTABASAUTI_E_NO_MEMORY,"brak pamieci");
        }
        o->dec=o->decs[0];
        o->dec_channels=sig;
    }
    o->out_pos=0;
    sauti_opus_ogg_rewind_asm(o,L->pkt0+2,L->preskip);
    return MAKTABASAUTI_OK;
}

static void mix_stream(Opus *o,const Link *L,int s,int n,int sch){
    int c,t;
    for(c=0;c<L->channels;c++){
        unsigned idx=L->map[c];
        int stream,ch;
        if(idx==255)continue;
        if(idx<(unsigned)(L->coupled*2)){stream=(int)(idx/2u);ch=(int)(idx%2u);}
        else{stream=L->coupled+(int)(idx-(unsigned)(L->coupled*2));ch=0;}
        if(stream!=s)continue;
        for(t=0;t<n;t++)o->pcm[t*L->channels+c]=o->pcm_ms[t*sch+ch];
    }
}

static int decode_ms(Opus *o,const uint8_t *data,size_t len,int fec){
    Link *L=&o->links[o->link];
    const uint8_t *p=data;
    size_t remain=len;
    int n_out=-1;
    int s;
    if(!o->decs||!o->pcm_ms||!o->pcm)return 0;
    for(s=0;s<L->streams;s++){
        SautiOpusPacket pk;
        int n,self=s<L->streams-1,sch=s<L->coupled?2:1;
        if(!sauti_opus_packet_parse_asm(p,remain,self,&pk))return 0;
        n=fec?sauti_opus_decoder_decode_fec_asm(o->decs[s],&pk,o->pcm_ms)
             :sauti_opus_decoder_decode_asm(o->decs[s],&pk,o->pcm_ms);
        if(n<=0)return 0;
        if(n_out<0){
            n_out=n;
            memset(o->pcm,0,(size_t)n*(size_t)L->channels*sizeof(float));
        }else if(n!=n_out)return 0;
        mix_stream(o,L,s,n_out,sch);
        if(pk.consumed>remain)return 0;
        p+=pk.consumed;
        remain-=pk.consumed;
    }
    return n_out<0?0:n_out;
}

static int conceal_ms(Opus *o,int samples){
    Link *L=&o->links[o->link];
    int n_out=-1;
    int s;
    if(!o->decs||!o->pcm_ms||!o->pcm||samples<=0)return 0;
    for(s=0;s<L->streams;s++){
        int n,sch=s<L->coupled?2:1;
        n=sauti_opus_decoder_conceal_asm(o->decs[s],samples,o->pcm_ms);
        if(n<=0)return 0;
        if(n_out<0){
            n_out=n;
            memset(o->pcm,0,(size_t)n*(size_t)L->channels*sizeof(float));
        }else if(n!=n_out)return 0;
        mix_stream(o,L,s,n_out,sch);
    }
    return n_out<0?0:n_out;
}

static int emit_hole(Opus *o,const Pkt *p){
    Link *L=&o->links[o->link];
    int n=0;
    uint32_t left;
    if(!o->fec_used){
        o->fec_used=p->hole;
        if(L->family!=0)n=decode_ms(o,o->blob+p->off,p->len,1);
        else{
            SautiOpusPacket pk;
            if(sauti_opus_packet_parse_asm(o->blob+p->off,p->len,0,&pk))
                n=sauti_opus_decoder_decode_fec_asm(o->dec,&pk,o->pcm);
        }
        if(n>0){
            if((uint32_t)n>o->fec_used)n=(int)o->fec_used;
            o->fec_used-=(uint32_t)n;
            return n;
        }
    }
    left=o->fec_used;
    if(!left)return 0;
    n=(int)(left>960u?960u:left);
    n-=n%120;
    if(n<=0){
        int c=(int)left;
        if(c%120)c+=120-c%120;
        if(L->family!=0)n=conceal_ms(o,c);
        else n=sauti_opus_decoder_conceal_asm(o->dec,c,o->pcm);
        if(n<=0)return 0;
        n=(int)left;
        o->fec_used=0;
        return n;
    }
    if(L->family!=0)n=conceal_ms(o,n);
    else n=sauti_opus_decoder_conceal_asm(o->dec,n,o->pcm);
    if(n<=0)return 0;
    if((uint32_t)n>o->fec_used)n=(int)o->fec_used;
    o->fec_used-=(uint32_t)n;
    return n;
}

static unsigned out_ch(const Opus *o,const Link *L){
    return (o->downmix && L->channels>2)?2u:(unsigned)L->channels;
}

static const float dm_coef[6][8][2]={
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0,0},{0,0},{0,0},{0,0},{0,0}},
    {{1.f,0.f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0,0},{0,0},{0,0},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0,0},{0,0},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.5f,0.5f},{0,0},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.5f,0.5f}}
};

static void downmix_pcm(Opus *o,int n){
    Link *L=&o->links[o->link];
    int ch=L->channels,t,c;
    float *pcm=o->pcm;
    if(!o->downmix||ch<=2||n<=0||!pcm)return;
    if(L->family==1&&ch>=3&&ch<=8){
        const float (*cf)[2]=dm_coef[ch-3];
        for(t=0;t<n;t++){
            float l=0.f,r=0.f;
            for(c=0;c<ch;c++){
                float x=pcm[t*ch+c];
                l+=x*cf[c][0];
                r+=x*cf[c][1];
            }
            pcm[t*2]=l;
            pcm[t*2+1]=r;
        }
        return;
    }
    {
        int nL=0,nR=0;
        float sL,sR;
        for(c=0;c<ch;c++){
            if(L->map[c]==255)continue;
            if(c&1)nR++; else nL++;
        }
        sL=nL?1.f/sqrtf((float)nL):0.f;
        sR=nR?1.f/sqrtf((float)nR):0.f;
        for(t=0;t<n;t++){
            float l=0.f,r=0.f;
            for(c=0;c<ch;c++){
                float x;
                if(L->map[c]==255)continue;
                x=pcm[t*ch+c];
                if(c&1)r+=x*sR; else l+=x*sL;
            }
            pcm[t*2]=l;
            pcm[t*2+1]=r;
        }
    }
}

maktabasauti_result_t sauti_opus_ogg_produce_asm(Opus *o){
    Link *L=&o->links[o->link];
    for(;;){
        Pkt *p;
        SautiOpusPacket pk;
        int n;
        size_t skip;
        if(o->live)trim_live(o);
        if(o->pkt_i>=L->pkt0+L->npkt){
            if(o->live&&!o->pull_eof){
                maktabasauti_result_t r=live_more(o);
                if(r==MAKTABASAUTI_E_WOULD_BLOCK)return r;
                if(r!=MAKTABASAUTI_OK&&r!=MAKTABASAUTI_EOF)return r;
                continue;
            }
            return MAKTABASAUTI_EOF;
        }
        p=&o->pkts[o->pkt_i];
        if(!p->dur&&!p->hole){o->pkt_i++;o->fec_used=0;continue;}
        if(p->hole&&o->fec_used!=0xFFFFFFFFu){
            n=emit_hole(o,p);
            if(n>0){
                if(!o->fec_used)o->fec_used=0xFFFFFFFFu;
                sauti_opus_ogg_apply_gain_asm(o->pcm,(size_t)n*(size_t)L->channels,o->gain);
                downmix_pcm(o,n);
                skip=(size_t)n<o->skip_left?(size_t)n:(size_t)o->skip_left;
                o->skip_left-=skip;
                o->pcm_i=skip;
                o->pcm_n=(size_t)n;
                if(o->pcm_i<o->pcm_n)return MAKTABASAUTI_OK;
                continue;
            }
            o->fec_used=0xFFFFFFFFu;
        }
        if(!p->dur){o->pkt_i++;o->fec_used=0;continue;}
        o->pkt_i++;
        o->fec_used=0;
        if(L->family!=0){
            n=decode_ms(o,o->blob+p->off,p->len,0);
        }else{
            if(!sauti_opus_packet_parse_asm(o->blob+p->off,p->len,0,&pk))continue;
            n=sauti_opus_decoder_decode_asm(o->dec,&pk,o->pcm);
        }
        if(n<=0)return oerr(o,MAKTABASAUTI_E_CORRUPT_DATA,"pakiet Opus nie daje sie zdekodowac");
        sauti_opus_ogg_apply_gain_asm(o->pcm,(size_t)n*(size_t)L->channels,o->gain);
        downmix_pcm(o,n);
        skip=(size_t)n<o->skip_left?(size_t)n:(size_t)o->skip_left;
        o->skip_left-=skip;
        o->pcm_i=skip;
        o->pcm_n=(size_t)n;
        if(o->pcm_i<o->pcm_n)return MAKTABASAUTI_OK;
    }
}

void sauti_opus_ogg_fill_info_asm(const Opus *o,maktabasauti_stream_info_t *info){
    const Link *L=&o->links[o->link];
    memset(info,0,sizeof *info);
    info->struct_size=sizeof *info;
    info->sample_rate=48000;
    info->channels=out_ch(o,L);
    info->flags=o->live
        ?(MAKTABASAUTI_STREAM_LIVE|MAKTABASAUTI_STREAM_VBR|MAKTABASAUTI_STREAM_GAPLESS_TRIMMED)
        :(MAKTABASAUTI_STREAM_SEEKABLE|MAKTABASAUTI_STREAM_VBR|MAKTABASAUTI_STREAM_GAPLESS_TRIMMED);
    info->channel_mask=info->channels==1?MAKTABASAUTI_LAYOUT_MONO:info->channels==2?MAKTABASAUTI_LAYOUT_STEREO:0;
    info->native_format=MAKTABASAUTI_FORMAT_F32;
    info->total_frames=o->live?MAKTABASAUTI_UNKNOWN_LENGTH:L->total;
    info->priming_frames=L->preskip;
    info->end_padding_frames=(!o->live&&L->dur_total>L->preskip+L->total)?L->dur_total-L->preskip-L->total:0;
    info->bitrate=L->bitrate;
    memcpy(info->codec_name,"opus",5);
    memcpy(info->codec_profile,"Opus",5);
    memcpy(info->container_name,"ogg",4);
}

maktabasauti_result_t sauti_opus_ogg_end_link_asm(Opus *o){
    Link *L=&o->links[o->link];
    if(o->link+1<o->nlinks){
        maktabasauti_result_t r;
        o->link++;
        r=sauti_opus_ogg_setup_link_asm(o);
        if(r!=MAKTABASAUTI_OK)return r;
        return MAKTABASAUTI_E_FORMAT_CHANGED;
    }
    if(L->missing_eos)return oerr(o,MAKTABASAUTI_E_TRUNCATED,"brak EOS");
    return MAKTABASAUTI_EOF;
}

maktabasauti_result_t sauti_opus_ogg_read_asm(void *state,void *dst,size_t dst_frames,size_t *frames){
    Opus *o=(Opus*)state;
    float *out=(float*)dst;
    size_t done=0;
    *frames=0;
    if(o->pend!=MAKTABASAUTI_OK)return o->pend;
    while(done<dst_frames){
        Link *L=&o->links[o->link];
        size_t have,take,ch=(size_t)out_ch(o,L);
        if(o->pcm_i>=o->pcm_n){
            maktabasauti_result_t r;
            if(o->out_pos>=L->total){
                if(done){*frames=done;return MAKTABASAUTI_OK;}
                r=sauti_opus_ogg_end_link_asm(o);
                if(r==MAKTABASAUTI_OK)continue;
                return r;
            }
            r=sauti_opus_ogg_produce_asm(o);
            if(r==MAKTABASAUTI_EOF){
                if(done){*frames=done;return MAKTABASAUTI_OK;}
                r=sauti_opus_ogg_end_link_asm(o);
                if(r==MAKTABASAUTI_OK)continue;
                return r;
            }
            if(r!=MAKTABASAUTI_OK){
                if(r==MAKTABASAUTI_E_WOULD_BLOCK){
                    if(done){*frames=done;return MAKTABASAUTI_OK;}
                    return r;
                }
                o->pend=r;
                if(done){*frames=done;return MAKTABASAUTI_OK;}
                return r;
            }
            continue;
        }
        have=o->pcm_n-o->pcm_i;
        if((uint64_t)have>L->total-o->out_pos)have=(size_t)(L->total-o->out_pos);
        take=dst_frames-done;
        if(take>have)take=have;
        memcpy(out+done*ch,o->pcm+o->pcm_i*ch,take*ch*sizeof(float));
        o->pcm_i+=take;
        o->out_pos+=take;
        done+=take;
        if(o->out_pos>=L->total)o->pcm_i=o->pcm_n;
    }
    *frames=done;
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_ogg_seek_asm(void *state,uint64_t frame,uint32_t flags,uint64_t *actual){
    Opus *o=(Opus*)state;
    Link *L=&o->links[o->link];
    uint64_t target,from;
    size_t lo,hi,i0;
    (void)flags;
    if(o->live)return MAKTABASAUTI_E_NOT_SEEKABLE;
    if(frame>L->total)return MAKTABASAUTI_E_OUT_OF_RANGE;
    target=frame+L->preskip;
    {
        uint64_t preroll=L->has_silk?O_PREROLL_SILK_P:O_PREROLL_CELT_P;
        from=target>preroll?target-preroll:0;
    }
    lo=L->pkt0+2;
    hi=L->pkt0+L->npkt;
    i0=lo;
    while(lo<hi){
        size_t mid=lo+(hi-lo)/2u;
        if(o->pkts[mid].start<=from){i0=mid;lo=mid+1;}else hi=mid;
    }
    if(i0>=L->pkt0+L->npkt&&L->npkt>2)i0=L->pkt0+L->npkt-1;
    o->out_pos=frame;
    sauti_opus_ogg_rewind_asm(o,i0,target>o->pkts[i0].start?target-o->pkts[i0].start:0);
    if(actual)*actual=frame;
    return MAKTABASAUTI_OK;
}

void *sauti_opus_ogg_host_alloc(void *user,size_t n){
    const maktabasauti_host_t *h=(const maktabasauti_host_t *)user;
    return h->alloc(h->user,n);
}
void sauti_opus_ogg_host_free(void *user,void *p){
    const maktabasauti_host_t *h=(const maktabasauti_host_t *)user;
    h->free(h->user,p);
}

void sauti_opus_ogg_free_all_asm(Opus *o){
    const maktabasauti_host_t *h;
    int i,k;
    if(!o)return;
    h=o->host;
    for(i=0;i<o->nlinks;i++){
        Link *L=&o->links[i];
        if(L->vendor)h->free(h->user,L->vendor);
        for(k=0;k<L->ncmt;k++)if(L->cmt[k])h->free(h->user,L->cmt[k]);
        if(L->cmt)h->free(h->user,L->cmt);
    }
    if(o->decs){
        unsigned di;
        for(di=0;di<o->nstreams;di++)if(o->decs[di])sauti_opus_decoder_free_asm(o->decs[di]);
        h->free(h->user,o->decs);
    }else if(o->dec)sauti_opus_decoder_free_asm(o->dec);
    if(o->pcm_ms)h->free(h->user,o->pcm_ms);
    if(o->pcm)h->free(h->user,o->pcm);
    if(o->file)h->free(h->user,o->file);
    if(o->blob)h->free(h->user,o->blob);
    if(o->pkts)h->free(h->user,o->pkts);
    h->free(h->user,o);
}

maktabasauti_result_t sauti_opus_ogg_open_asm(const maktabasauti_codec_t *self,const maktabasauti_host_t *host,maktabasauti_reader_t *reader,
                                             maktabasauti_stream_info_t *info,void **state){
    Opus *o;
    maktabasauti_result_t r;
    int i;
    (void)self;
    *state=NULL;
    if(!host||!host->alloc||!host->free||!host->read||!host->realloc||!info)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    o=(Opus *)host->alloc(host->user,sizeof *o);
    if(!o)return MAKTABASAUTI_E_NO_MEMORY;
    memset(o,0,sizeof *o);
    o->host=host;
    o->mem.alloc=sauti_opus_ogg_host_alloc;
    o->mem.release=sauti_opus_ogg_host_free;
    o->mem.user=(void *)host;
    o->rd=reader;
    o->dx_expect_bos=1;
    o->dx_link=-1;
    o->live=is_live(host,reader);
    o->downmix=0;
    if(host->struct_size>=96u && host->option){
        const char *v=host->option(host->user,"opus.downmix");
        if(v&&(!strcmp(v,"stereo")||!strcmp(v,"on")||!strcmp(v,"1")||!strcmp(v,"2")))o->downmix=1;
    }
    if(o->live){
        for(;;){
            r=live_more(o);
            if(r==MAKTABASAUTI_E_WOULD_BLOCK){sauti_opus_ogg_free_all_asm(o);return r;}
            if(r!=MAKTABASAUTI_OK&&r!=MAKTABASAUTI_EOF){sauti_opus_ogg_free_all_asm(o);return r;}
            if(o->nlinks>=1&&o->links[0].npkt>=2)break;
            if(o->pull_eof){sauti_opus_ogg_free_all_asm(o);return oerr(o,MAKTABASAUTI_E_TRUNCATED,"brak naglowkow Opus");}
        }
    }else{
        r=sauti_opus_ogg_load_file_asm(o,reader);
        if(r!=MAKTABASAUTI_OK){host->free(host->user,o);return r;}
        r=sauti_opus_ogg_demux_asm(o);
        if(r!=MAKTABASAUTI_OK){sauti_opus_ogg_free_all_asm(o);return r;}
        for(i=0;i<o->nlinks;i++){
            r=sauti_opus_ogg_parse_link_asm(o,i);
            if(r!=MAKTABASAUTI_OK){sauti_opus_ogg_free_all_asm(o);return r;}
        }
    }
    {
        int maxch=0;
        for(i=0;i<o->nlinks;i++)if(o->links[i].channels>maxch)maxch=o->links[i].channels;
        if(maxch<1){sauti_opus_ogg_free_all_asm(o);return MAKTABASAUTI_E_NO_MEMORY;}
        o->pcm=(float *)host->alloc(host->user,sizeof(float)*5760u*(unsigned)maxch);
        if(!o->pcm){sauti_opus_ogg_free_all_asm(o);return MAKTABASAUTI_E_NO_MEMORY;}
        o->pcm_ms=(float *)host->alloc(host->user,sizeof(float)*5760u*2u);
        if(!o->pcm_ms){sauti_opus_ogg_free_all_asm(o);return MAKTABASAUTI_E_NO_MEMORY;}
    }
    o->link=0;
    r=sauti_opus_ogg_setup_link_asm(o);
    if(r!=MAKTABASAUTI_OK){sauti_opus_ogg_free_all_asm(o);return r;}
    sauti_opus_ogg_fill_info_asm(o,info);
    *state=o;
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_ogg_reset_asm(void *state){
    Opus *o=(Opus *)state;
    if(o->live)return MAKTABASAUTI_E_NOT_SEEKABLE;
    o->link=0;
    return sauti_opus_ogg_setup_link_asm(o);
}

maktabasauti_result_t sauti_opus_ogg_flush_asm(void *state){
    ((Opus *)state)->pend=MAKTABASAUTI_OK;
    return MAKTABASAUTI_OK;
}

static int fold_ascii(unsigned char c){return (c>='A'&&c<='Z')?(int)(c-'A'+'a'):(int)c;}
static int name_eq(const char *a,const char *b){
    size_t i=0;
    for(;a[i]||b[i];i++)if(fold_ascii((unsigned char)a[i])!=fold_ascii((unsigned char)b[i]))return 0;
    return 1;
}
static int field_is(const char *field,const char *key){
    size_t i=0;
    if(!key[0])return 0;
    for(;key[i];i++)if(fold_ascii((unsigned char)field[i])!=fold_ascii((unsigned char)key[i]))return 0;
    return field[i]=='=';
}
static maktabasauti_result_t write_tag(char *buf,size_t cap,size_t *needed,const char *s){
    size_t n=strlen(s)+1u;
    if(needed)*needed=n;
    if(!buf||cap<n)return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buf,s,n);
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_ogg_get_tag_asm(const void *state,const char *key,char *buf,size_t cap,size_t *needed){
    const Opus *o=(const Opus *)state;
    const Link *L;
    int i;
    if(!o||!key)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    L=&o->links[o->link];
    if(name_eq(key,"vendor"))return write_tag(buf,cap,needed,L->vendor?L->vendor:"");
    for(i=0;i<L->ncmt;i++){
        const char *eq;
        if(!L->cmt[i])continue;
        eq=strchr(L->cmt[i],'=');
        if(!eq||!field_is(L->cmt[i],key))continue;
        return write_tag(buf,cap,needed,eq+1);
    }
    return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
}

const char *sauti_opus_ogg_last_error_asm(const void *state){
    return state?((const Opus *)state)->err:NULL;
}

maktabasauti_result_t sauti_opus_ogg_get_info_asm(const void *state,maktabasauti_stream_info_t *info){
    if(!state||!info)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    sauti_opus_ogg_fill_info_asm((const Opus *)state,info);
    return MAKTABASAUTI_OK;
}

void sauti_opus_ogg_close_asm(void *state){
    if(state)sauti_opus_ogg_free_all_asm((Opus *)state);
}
