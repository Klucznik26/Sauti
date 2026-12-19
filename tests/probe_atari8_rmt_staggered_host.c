/* Optional real-file SDK acceptance in staggered-write mode.
 * Same CLI and checks as probe_atari8_rmt_recovered_host.c, with a timing
 * option added to every compared open. No decoder or legacy probe change. */
#include "maktabasauti/maktabasauti_codec.h"

static maktabasauti_result_t MAKTABASAUTI_CALL open_staggered(
    const maktabasauti_open_params_t *params,maktabasauti_decoder_t **out);

#define maktabasauti_decoder_open open_staggered
#define main recovered_host_main
#include "probe_atari8_rmt_recovered_host.c"
#undef main
#undef maktabasauti_decoder_open

static maktabasauti_result_t MAKTABASAUTI_CALL open_staggered(
    const maktabasauti_open_params_t *params,maktabasauti_decoder_t **out)
{
    maktabasauti_option_t options[8];
    CHECK(params && params->option_count<sizeof options/sizeof options[0]);
    for(size_t i=0;i<params->option_count;++i) {
        CHECK(strcmp(params->options[i].key,"rmt.write_timing"));
        options[i]=params->options[i];
    }
    options[params->option_count].key="rmt.write_timing";
    options[params->option_count].value="staggered";
    maktabasauti_open_params_t timed=*params;
    timed.options=options;
    ++timed.option_count;
    return maktabasauti_decoder_open(&timed,out);
}

int main(int argc,char **argv)
{
    puts("RMT SDK write timing: staggered (all compared routes)");
    return recovered_host_main(argc,argv);
}
