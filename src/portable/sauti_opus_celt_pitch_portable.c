/* C equivalent of sauti_opus_celt_pitch.asm. PORTABLE=1 and MSan. */
#include <stdlib.h>

#define DECODE_BUFFER 2048
#define PLC_PITCH_LAG_MAX 720
#define PLC_PITCH_LAG_MIN 100

void sauti_opus_celt_autocorr_asm(const float *x,float *ac,const float *window,int overlap,int lag,int n);
void sauti_opus_celt_lpc_asm(float *lpc,const float *ac,int p);

static void find_best_pitch(const float *xcorr,const float *y,int len,int max_pitch,int *best_pitch){
    float Syy=1,best_num[2]={-1,-1},best_den[2]={0,0};
    best_pitch[0]=0;
    best_pitch[1]=1;
    for(int j=0;j<len;++j)Syy+=y[j]*y[j];
    for(int i=0;i<max_pitch;++i){
        if(xcorr[i]>0){
            float x16=xcorr[i]*1e-12f,num=x16*x16;
            if(num*best_den[1]>best_num[1]*Syy){
                if(num*best_den[0]>best_num[0]*Syy){
                    best_num[1]=best_num[0];best_den[1]=best_den[0];best_pitch[1]=best_pitch[0];
                    best_num[0]=num;best_den[0]=Syy;best_pitch[0]=i;
                }else{
                    best_num[1]=num;best_den[1]=Syy;best_pitch[1]=i;
                }
            }
        }
        Syy+=y[i+len]*y[i+len]-y[i]*y[i];
        if(Syy<1)Syy=1;
    }
}

void sauti_opus_celt_pitch_downsample_asm(float *const x[2],float *x_lp,int len,int C){
    float ac[5],lpc[4],lpc2[5],tmp=1.f,c1=.8f;
    for(int i=1;i<len>>1;++i)x_lp[i]=.25f*x[0][2*i-1]+.25f*x[0][2*i+1]+.5f*x[0][2*i];
    x_lp[0]=.25f*x[0][1]+.5f*x[0][0];
    if(C==2){
        for(int i=1;i<len>>1;++i)x_lp[i]+=.25f*x[1][2*i-1]+.25f*x[1][2*i+1]+.5f*x[1][2*i];
        x_lp[0]+=.25f*x[1][1]+.5f*x[1][0];
    }
    sauti_opus_celt_autocorr_asm(x_lp,ac,NULL,0,4,len>>1);
    ac[0]*=1.0001f;
    for(int i=1;i<=4;++i)ac[i]-=ac[i]*(.008f*(float)i)*(.008f*(float)i);
    sauti_opus_celt_lpc_asm(lpc,ac,4);
    for(int i=0;i<4;++i){tmp=.9f*tmp;lpc[i]=lpc[i]*tmp;}
    lpc2[0]=lpc[0]+.8f;
    lpc2[1]=lpc[1]+c1*lpc[0];
    lpc2[2]=lpc[2]+c1*lpc[1];
    lpc2[3]=lpc[3]+c1*lpc[2];
    lpc2[4]=c1*lpc[3];
    {
        float m0=0,m1=0,m2=0,m3=0,m4=0;
        for(int i=0;i<len>>1;++i){
            float sum=x_lp[i];
            sum+=lpc2[0]*m0;sum+=lpc2[1]*m1;sum+=lpc2[2]*m2;sum+=lpc2[3]*m3;sum+=lpc2[4]*m4;
            m4=m3;m3=m2;m2=m1;m1=m0;m0=x_lp[i];
            x_lp[i]=sum;
        }
    }
}

int sauti_opus_celt_pitch_search_asm(const float *x_lp,const float *y,int len,int max_pitch){
    float x_lp4[DECODE_BUFFER/4]={0},y_lp4[DECODE_BUFFER/4+64]={0},xcorr[DECODE_BUFFER/4]={0};
    int best_pitch[2]={0,0},lag=len+max_pitch,offset;
    for(int j=0;j<len>>2;++j)x_lp4[j]=x_lp[2*j];
    for(int j=0;j<lag>>2;++j)y_lp4[j]=y[2*j];
    for(int i=0;i<max_pitch>>2;++i){
        float sum=0;
        for(int j=0;j<len>>2;++j)sum+=x_lp4[j]*y_lp4[i+j];
        xcorr[i]=sum;
    }
    find_best_pitch(xcorr,y_lp4,len>>2,max_pitch>>2,best_pitch);
    for(int i=0;i<max_pitch>>1;++i){
        xcorr[i]=0;
        if(abs(i-2*best_pitch[0])>2&&abs(i-2*best_pitch[1])>2)continue;
        float sum=0;
        for(int j=0;j<len>>1;++j)sum+=x_lp[j]*y[i+j];
        xcorr[i]=sum<-1.f?-1.f:sum;
    }
    find_best_pitch(xcorr,y,len>>1,max_pitch>>1,best_pitch);
    if(best_pitch[0]>0&&best_pitch[0]<(max_pitch>>1)-1){
        float a=xcorr[best_pitch[0]-1],b=xcorr[best_pitch[0]],c=xcorr[best_pitch[0]+1];
        if(c-a>.7f*(b-a))offset=1;
        else if(a-c>.7f*(b-c))offset=-1;
        else offset=0;
    }else offset=0;
    return 2*best_pitch[0]-offset;
}

int sauti_opus_celt_plc_pitch_search_asm(float *const decode_mem[2],int C){
    float lp_pitch_buf[DECODE_BUFFER>>1];
    int pitch_index;
    sauti_opus_celt_pitch_downsample_asm(decode_mem,lp_pitch_buf,DECODE_BUFFER,C);
    pitch_index=sauti_opus_celt_pitch_search_asm(lp_pitch_buf+(PLC_PITCH_LAG_MAX>>1),lp_pitch_buf,DECODE_BUFFER-PLC_PITCH_LAG_MAX,PLC_PITCH_LAG_MAX-PLC_PITCH_LAG_MIN);
    return PLC_PITCH_LAG_MAX-pitch_index;
}
