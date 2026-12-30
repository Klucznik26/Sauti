# Invoke from repository root with make -f tests/atari8_whole.mk whole-mpt
include Makefile
.PHONY: whole-mpt
whole-mpt: $(OBJDIR)/probe_atari8_mpt_whole
$(OBJDIR)/probe_atari8_mpt_whole: tests/probe_atari8_mpt_whole.c tests/atari8_whole_pcm.h $(MKS_MPT_HEADERS) $(MKS_DEPS) | $(OBJDIR)
	$(CC) $(CFLAGS) -O2 $(MKS_INC) -o $@ $< $(MKS_DEPS) -lm -lpthread -no-pie -z noexecstack

.PHONY: test-atari8-release
test-atari8-release: $(OBJDIR)/test_atari8_release
	./$<
$(OBJDIR)/test_atari8_release: tests/test_atari8_release.c $(MKS_DEPS) | $(OBJDIR)
	$(CC) $(CFLAGS) $(MKS_INC) -o $@ $< $(MKS_DEPS) -lm -lpthread -no-pie -z noexecstack
