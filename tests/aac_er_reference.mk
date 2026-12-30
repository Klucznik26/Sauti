include Makefile
.PHONY: check-er-scalable
check-er-scalable: $(OBJDIR)/er_scalable_fdk
	ASAN_OPTIONS=detect_leaks=0 ./$<
$(OBJDIR)/er_scalable_fdk: tests/er_scalable_fdk.c $(AAC_CPE_SRC) $(AAC_LC_FRAME_SRC) $(AAC_LC_SECTIONS_SRC) $(AAC_SYNTAX_SRC) $(AAC_SCALEFACTORS_SRC) $(AAC_SPECTRAL_DATA_SRC) $(AAC_TABLES_SRC) $(AAC_HUFFMAN_SRC) $(AAC_SPECTRAL_SRC) $(AAC_LC_SYNTH_SRC) $(AAC_DEQUANT_SRC) $(AAC_IMDCT_SRC) $(AAC_WINDOW_SRC) $(AAC_BANDS_SRC) $(AAC_PNS_SRC) $(AAC_TNS_SRC) $(AAC_HEADERS_ASM) $(AAC_HUFFMAN_ASM) $(AAC_SPECTRAL_ASM) $(AAC_DSP_ASM) $(AAC_IMDCT_ASM) $(AAC_DEQUANT_ASM) src/decoders/modern/aac/sauti_aac_scalable.c include/sauti_aac_scalable.h src/decoders/modern/aac/sauti_aac_scalable_hcr.h $(FDK)/lib/libfdk-aac.a | $(OBJDIR)
	$(CC) $(AAC_SAN_FLAGS) -ffp-contract=off -fno-sanitize-recover=undefined -Iinclude -isystem $(FDK)/include/fdk-aac -o $@ $(filter %.c %.o %.a,$^) -lstdc++ -lm -no-pie

.PHONY: check-er-mux
check-er-mux: $(OBJDIR)/er_scalable_mux
	./$<
$(OBJDIR)/er_scalable_mux: tests/er_scalable_fdk.c tests/er_scalable_mux.h $(MKS_DEPS) $(MKS_THIRD) $(FDK)/lib/libfdk-aac.a | $(OBJDIR)
	$(CC) $(CFLAGS) -O1 -g -DER_MUX $(MKS_INC) -isystem $(FDK)/include/fdk-aac $(shell pkg-config --cflags libavformat libavcodec libavutil) -o $@ $< $(MKS_DEPS) $(FDK)/lib/libfdk-aac.a $(shell pkg-config --libs libavformat libavcodec libavutil) -lstdc++ -lm -lpthread -no-pie
