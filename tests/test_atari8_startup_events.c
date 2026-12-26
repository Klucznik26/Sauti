#include "atari8_startup_events.h"
#include <assert.h>

static bool replay(Atari8Core *core, const char *trace, unsigned *writes, uint32_t *clocks)
{
    FILE *f = tmpfile();
    assert(f);
    assert(fputs(trace, f) >= 0);
    rewind(f);
    bool result = atari8_startup_events(core, f, writes, clocks);
    assert(!fclose(f));
    return result;
}

int main(void)
{
    unsigned cases = 0;
    for (unsigned ntsc=0; ntsc<2; ++ntsc) for (unsigned stereo=0; stereo<2; ++stereo) {
        Atari8Core actual, expected, before;
        atari8_core_reset(&actual, ntsc!=0, stereo!=0);
        /* Never test zero writes on an already zeroed chip alone. Invalid
         * low-byte addresses used to give the same PCM as a silent preroll. */
        for (unsigned chip=0;chip<=stereo;++chip) {
            uint16_t base=(uint16_t)(0xd200+chip*16);
            for (unsigned reg=0;reg<=8;++reg)
                assert(atari8_core_write(&actual,(uint16_t)(base+reg),(uint8_t)(reg+1)));
            assert(atari8_core_write(&actual,(uint16_t)(base+15),0));
        }
        expected=before=actual;
        assert(atari8_approximate_mono_init(&actual));
        assert(replay(&expected,
            "W 0 0 3230 D208 00\nW 0 0 3236 D20F 03\nW 0 0 3243 D208 00\n"
            "W 0 0 3253 D207 00\nW 0 0 3263 D206 00\nW 0 0 3273 D205 00\n"
            "W 0 0 3283 D204 00\nW 0 0 3293 D203 00\nW 0 0 3303 D202 00\n"
            "W 0 0 3313 D201 00\nW 0 0 3323 D200 00\nB 35568 0 312\n",
            &(unsigned){0},&(uint32_t){0}));
        atari8_core_step(&before,35568);
        assert(!memcmp(&actual,&expected,sizeof(actual)));
        assert(memcmp(&actual,&before,sizeof(actual)));
        ++cases;
        atari8_core_reset(&actual, ntsc!=0, stereo!=0);
        expected = actual;
        unsigned writes=777;
        uint32_t clocks=888;
        const char *trace="W\t0\t0\t4\tD20F\t00\nW\t0\t0\t68\tD21F\t03\n"
                          "W\t0\t0\t72\tD200\t07\nW\t0\t0\t76\tD211\tAF\n"
                          "W\t0\t0\t80\tD209\t00\nB\t114\t0\t156\n"
                          "W\t1\t1\t118\tD200\tFF\n";
        assert(replay(&actual,trace,&writes,&clocks));
        assert(writes==5 && clocks==114);
        atari8_core_step(&expected,4); assert(atari8_core_write(&expected,0xd20f,0));
        atari8_core_step(&expected,64); assert(atari8_core_write(&expected,0xd21f,3));
        atari8_core_step(&expected,4); assert(atari8_core_write(&expected,0xd200,7));
        atari8_core_step(&expected,4); assert(atari8_core_write(&expected,0xd211,0xaf));
        atari8_core_step(&expected,4); assert(atari8_core_write(&expected,0xd209,0));
        atari8_core_step(&expected,34);
        assert(!memcmp(&actual,&expected,sizeof(actual)));
        ++cases;
        const char *bad[]={"", "B\t3\t0\t0\n", "B\t2000001\t0\t156\n",
            "W\t1\t0\t4\tD200\t00\nB\t5\t0\t156\n",
            "W\t0\t0\t4\tD300\t00\nB\t5\t0\t156\n",
            "W\t0\t0\t4\tD200\t100\nB\t5\t0\t156\n",
            "W\t0\t0\t4\tD200\t00\nB\t3\t0\t156\n",
            "W\t0\t0\t4\tD200\t00\nW\t0\t0\t3\tD200\t01\nB\t5\t0\t156\n",
            "W\t0\t0\t4\tD200\t00\n", "B\t4\t0\t156 garbage\n",
            "B\t-1\t0\t156\n", "B\t4\t0\t156", "X\n", "B\t18446744073709551616\t0\t156\n",
            "W\t0\t0\t4\t10000D200\t00\nB\t5\t0\t156\n",
            "W\t0\t0\t4\tD200\t100000000\nB\t5\t0\t156\n"};
        for (size_t i=0;i<sizeof(bad)/sizeof(*bad);++i) {
            before=actual; writes=777;clocks=888;
            assert(!replay(&actual,bad[i],&writes,&clocks));
            assert(writes==777 && clocks==888 && !memcmp(&actual,&before,sizeof(actual)));
            ++cases;
        }
        assert(replay(&actual,"B\t0\t0\t156\n",&writes,&clocks));
        assert(!writes && !clocks); ++cases;
    }
    for (unsigned limit=4096;limit<=4097;++limit) {
        Atari8Core core, before;
        atari8_core_reset(&core,false,true);before=core;
        unsigned writes=777;uint32_t clocks=888;
        FILE *input=tmpfile();assert(input);
        for (unsigned i=0;i<limit;++i) assert(fputs("W\t0\t0\t0\tD200\t00\n",input)>=0);
        assert(fputs("B\t0\t0\t156\n",input)>=0);rewind(input);
        bool ok=atari8_startup_events(&core,input,&writes,&clocks);
        assert(!fclose(input));
        if (limit==4096u) assert(ok && writes==4096u && clocks==0u);
        else assert(!ok && writes==777u && clocks==888u && !memcmp(&core,&before,sizeof(core)));
        ++cases;
    }
    printf("PASS: observed INIT replay: %u PAL/NTSC mono/stereo and transactional rejection cases\n",cases);
    return 0;
}
