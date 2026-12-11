/* C equivalent of sauti_opus_celt_imdct.asm. PORTABLE=1 and MSan. */
#include <stddef.h>
#include <stdint.h>

typedef struct { float r,i; } Cx;
typedef struct {
    unsigned n4;
    float *trig;
    Cx *tw;
} MdctSize;

static void fft_rec(const Cx *in,size_t istride,Cx *out,unsigned n,const Cx *tw,unsigned n0){
    if(n==1){out[0]=in[0];return;}
    unsigned p=(n%4==0)?4:(n%2==0)?2:(n%3==0)?3:5;
    unsigned m=n/p;
    unsigned q;
    for(q=0;q<p;++q)fft_rec(in+q*istride,istride*p,out+q*m,m,tw,n0);
    {
        Cx t[5],o[5];
        unsigned step=n0/n,k;
        for(k=0;k<m;++k){
            for(q=0;q<p;++q){
                Cx w=tw[(size_t)q*k*step%n0],v=out[q*m+k];
                t[q].r=v.r*w.r-v.i*w.i;
                t[q].i=v.r*w.i+v.i*w.r;
            }
            {
                unsigned r;
                for(r=0;r<p;++r){
                    Cx s=t[0];
                    for(q=1;q<p;++q){
                        Cx w=tw[(size_t)(((size_t)q*r*m)%n)*step%n0];
                        s.r+=t[q].r*w.r-t[q].i*w.i;
                        s.i+=t[q].r*w.i+t[q].i*w.r;
                    }
                    o[r]=s;
                }
                for(r=0;r<p;++r)out[r*m+k]=o[r];
            }
        }
    }
}

void sauti_opus_celt_imdct_asm(const MdctSize *ms,unsigned n,const float *in,float *out,const float *window,int overlap,int stride){
    int N=(int)n,N2=N>>1,N4=N>>2;
    const float *t=ms->trig;
    Cx z[480]={{0,0}},f[480];
    const float *xp1=in,*xp2=in+(size_t)stride*(size_t)(N2-1);
    int i;
    for(i=0;i<N4;++i){
        float yr=xp2[0]*t[i]+xp1[0]*t[N4+i];
        float yi=xp1[0]*t[i]-xp2[0]*t[N4+i];
        z[i].r=yi;
        z[i].i=yr;
        xp1+=2*stride;
        xp2-=2*stride;
    }
    fft_rec(z,1,f,(unsigned)N4,ms->tw,(unsigned)N4);
    {
        float *yp0=out+(overlap>>1);
        for(i=0;i<N4;++i){yp0[2*i]=f[i].r;yp0[2*i+1]=f[i].i;}
        float *yp1=out+(overlap>>1)+N2-2;
        for(i=0;i<((N4+1)>>1);++i){
            float re=yp0[1],im=yp0[0];
            float t0=t[i],t1=t[N4+i];
            float yr=re*t0+im*t1,yi=re*t1-im*t0;
            re=yp1[1];
            im=yp1[0];
            yp0[0]=yr;
            yp1[1]=yi;
            t0=t[N4-i-1];
            t1=t[N2-i-1];
            yr=re*t0+im*t1;
            yi=re*t1-im*t0;
            yp1[0]=yr;
            yp0[1]=yi;
            yp0+=2;
            yp1-=2;
        }
    }
    {
        float *xq=out+overlap-1,*yq=out;
        const float *w1=window,*w2=window+overlap-1;
        for(i=0;i<overlap/2;++i){
            float x1=*xq,x2=*yq;
            *yq++=*w2*x2-*w1*x1;
            *xq--=*w1*x2+*w2*x1;
            ++w1;
            --w2;
        }
    }
}

void sauti_opus_celt_deemph_asm(const float *x,float *pcm,int n,int cc,int c,float *mem){
    int j;
    float m=*mem;
    for(j=0;j<n;++j){
        float tmp=x[j]+m;
        m=0.8500061035f*tmp;
        pcm[j*cc+c]=tmp*(1.f/32768.f);
    }
    *mem=m;
}
