/* Caller provides CHECK with path diagnostics and an open decoder at frame zero. */
static void check_whole_pcm(const char *path, maktabasauti_decoder_t *d,
                            uint64_t frames, unsigned channels, FILE *capture)
{
    CHECK(channels==1 || channels==2);
    CHECK(frames && frames<=48000u*3600);
    int16_t *pcm=malloc(frames*channels*sizeof *pcm);
    CHECK(pcm);
    size_t n,at=0;
    while (at<frames) {
        size_t want=frames-at<997?frames-at:997;
        CHECK(maktabasauti_decoder_read(d,pcm+at*channels,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK && n==want);
        at+=n;
    }
    int16_t block[2*251];
    CHECK(maktabasauti_decoder_read(d,block,251,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF && n==0);
    uint64_t targets[]={frames/2,frames>17?frames-17:0,frames};
    for (unsigned i=0;i<3;i++) {
        uint64_t actual;
        CHECK(maktabasauti_decoder_seek(d,targets[i],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==targets[i]);
        size_t want=frames-actual<251?frames-actual:251;
        CHECK(maktabasauti_decoder_read(d,block,251,MAKTABASAUTI_FORMAT_S16,&n)==(want?MAKTABASAUTI_OK:MAKTABASAUTI_EOF));
        CHECK(n==want && !memcmp(block,pcm+actual*channels,n*channels*sizeof *pcm));
    }
    CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
    for (at=0;at<frames;at+=n) {
        CHECK(maktabasauti_decoder_read(d,block,251,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK);
        CHECK(n && n<=251 && n<=frames-at && !memcmp(block,pcm+at*channels,n*channels*sizeof *pcm));
    }
    CHECK(maktabasauti_decoder_read(d,block,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF && !n);
    if(capture)CHECK(fwrite(pcm,channels*sizeof *pcm,frames,capture)==frames);
    free(pcm);
}
