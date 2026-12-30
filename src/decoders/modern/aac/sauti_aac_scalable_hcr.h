#ifndef SAUTI_AAC_SCALABLE_HCR_H
#define SAUTI_AAC_SCALABLE_HCR_H
/* Private to the scalable channel parser. All positions within HCR are
 * relative to the spectral payload, never the beginning of the AU. */
#include "sauti_aac_spectral.h"
#include "sauti_aac_tables.h"

typedef struct { uint32_t bits,longest; } HcrHeader;
typedef struct { uint16_t left,right; } HcrSegment;
typedef struct { uint16_t line; uint8_t book,width; } HcrWord;

static int hcr_header(const uint8_t *au,size_t length,size_t *pos,HcrHeader *h){
    if(!h)return 1;
    return take(au,length,pos,14,&h->bits) && take(au,length,pos,6,&h->longest)
        && h->bits<=12288 && h->longest<=49 && h->longest<=h->bits
        && (!h->bits || h->longest);
}

static int hcr_spectrum(const uint8_t *au,size_t length,size_t *pos,HcrHeader h,
        const SautiAacIcsInfo *ics,const SautiAacSections *sections,const uint16_t *limits,
        const uint16_t *offsets,unsigned stride,int32_t *quant){
    static const uint8_t maxbits[]={0,11,9,20,16,13,11,14,12,17,14,49,
        0,0,0,0,14,17,21,21,25,25,29,29,29,29,33,33,33,37,37,41};
    static const uint16_t lav[]={15,31,47,63,95,127,159,191,223,255,319,383,511,767,1023,2047};
    if(h.bits>length*8-*pos)return 0;
    uint8_t books[8][64]={{0}};
    for(unsigned i=0;i<sections->section_count;i++){
        const SautiAacSection *s=&sections->sections[i];
        unsigned b=s->codebook;
        if(!b || b>11)continue;
        if(limits && limits[i]){
            for(b=16;b<32 && lav[b-16]!=limits[i];b++){}
            if(b==32)return 0;
        }
        for(unsigned j=s->first_sfb;j<s->end_sfb;j++)books[s->group][j]=(uint8_t)b;
    }
    HcrWord words[512];
    unsigned count=0;
    /* Priority first, then four-line stripes across all grouped windows. */
    for(unsigned priority=22;priority;priority--)
    for(unsigned b=0;b<ics->max_sfb;b++)
    for(unsigned line=offsets[b];line<offsets[b+1];line+=4){
        unsigned window=0;
        for(unsigned g=0;g<ics->group_count;g++){
            unsigned book=books[g][b];
            unsigned rank=book>=16?book-10:book==11?22:(book+1)/2;
            if(rank==priority){
                unsigned step=book<=4?4:2;
                for(unsigned w=0;w<ics->group_length[g];w++)
                for(unsigned j=0;j<4;j+=step){
                    unsigned dest=(window+w)*stride+line+j;
                    if(dest+step>1024 || count>=512)return 0;
                    words[count++]=(HcrWord){(uint16_t)dest,book>=16?11:book,maxbits[book]};
                }
            }
            window+=ics->group_length[g];
        }
    }
    memset(quant,0,1024*sizeof *quant);
    if(!count)return h.bits==0;
    HcrSegment seg[512];
    unsigned num=0,end=0;
    for(;num<count;num++){
        unsigned width=words[num].width<h.longest?words[num].width:h.longest;
        if(end+width>h.bits)break;
        seg[num]=(HcrSegment){end,end+width};
        end+=width;
    }
    if(!num)return 0;
    seg[num-1].right=h.bits;
    SautiAacHuffNode tree[SAUTI_AAC_HUFF_MAX_NODES];
    unsigned cached=0,largest=0;
    size_t nodes=0;
    /* Each successive set reverses direction. In trial t, word i uses
     * segment (i+t) mod num. Save unfinished prefixes across trials. */
    uint8_t prefix[512][7],used[512];
    for(unsigned base=0,set=0;base<count;base+=num,set++){
        unsigned n=count-base<num?count-base:num,remaining=n;
        memset(used,0,n);
        memset(prefix,0,n*sizeof *prefix);
        for(unsigned trial=0;trial<(set?num:1) && remaining;trial++)
        for(unsigned i=0;i<n;i++){
            HcrSegment *s=&seg[(i+trial)%num];
            if(used[i]==255 || s->left==s->right)continue;
            HcrWord word=words[base+i];
            unsigned bits=used[i],limit=word.width<h.longest?word.width:h.longest;
            unsigned available=s->right-s->left;
            unsigned add=available<limit-bits?available:limit-bits;
            for(unsigned k=0;k<add;k++){
                size_t bit=*pos+((set&1)?s->right-1u-k:s->left+k);
                prefix[i][(bits+k)/8]|=((au[bit/8]>>(7-bit%8))&1u)<<(7-(bits+k)%8);
            }
            if(cached!=word.book){
                cached=word.book;
                nodes=sauti_aac_standard_tree_build(cached,tree,SAUTI_AAC_HUFF_MAX_NODES);
                if(!nodes)return 0;
            }
            size_t consumed=0;
            int32_t tuple[4];
            unsigned advance=add;
            if(sauti_aac_spectral_decode(cached,prefix[i],sizeof prefix[i],&consumed,tree,nodes,tuple)
               && consumed<=bits+add){
                if(consumed<=bits)return 0;
                advance=(unsigned)consumed-bits;
                memcpy(quant+word.line,tuple,(cached<=4?4:2)*sizeof *tuple);
                if(consumed>largest)largest=(unsigned)consumed;
                used[i]=255;
                remaining--;
            }else{
                if(bits+add==limit)return 0;
                used[i]=(uint8_t)(bits+add);
            }
            if(set&1)s->right-=advance;
            else s->left+=advance;
        }
        if(remaining)return 0;
    }
    for(unsigned i=0;i<num;i++)if(seg[i].left!=seg[i].right)return 0;
    if(largest!=h.longest)return 0;
    *pos+=h.bits;
    return 1;
}
#endif
