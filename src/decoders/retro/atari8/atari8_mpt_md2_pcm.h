#ifndef ATARI8_MPT_MD2_PCM_H
#define ATARI8_MPT_MD2_PCM_H
#include "atari8_mpt_md2_player.h"
#include "atari8_mpt_init.h"
typedef struct {
    uint16_t init_address,volume_address;
    bool refresh;
} Atari8MptMd2PcmProfile;
/* Private original MPT 2.4 MD2 controller/timed-PCM bridge. INIT 6 changes
 * native idle melody/drum state and queues D207=$18 through the first K2
 * boundary atomically. Fresh DAC row 0 is required; warm entry retains it.
 * Borrows parsed module/bank in player. Already initialized/drained mono
 * audio is required, with entry >= its cycle. No CPU state is imported.
 * init_address describes the unmodified layout, including resident idle $18
 * at INIT+$144. No guest RAM mutation or bank binding is performed.
 * Optional headless refresh applies to both INIT and all pair CPU segments.
 * No video DMA/IRQ/WSYNC. Keep one consistent refresh mode across the stream.
 * All mutable objects and outputs must occupy disjoint storage; failed
 * operations leave player, audio and output unchanged. No allocation. */
Atari8MptResult atari8_mpt_md2_pcm_init(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,
    const Atari8MptMd2PcmProfile *profile,uint64_t entry,
    Atari8MptSamplerInitFrame *out);
/* Queue one uninterrupted pair from the drained audio's current cycle.
 * K2/K6 addresses derive from the same original INIT layout. Uses the
 * controller's copied DAC row; profile.volume_address must describe that
 * row's guest address for indexed-read timing. repeat selects the K2 loop
 * branch or final RTS. This is not a request to change controller mode.
 * NULL external_bytes resolves ONLY the known resident idle byte $18;
 * any other unmapped read returns UNSUPPORTED. A supplied pair gives exact
 * external guest bytes, never replacing mapped sample reads. Sequence and
 * normal instruments do not advance. Drain audio before the next pair.
 * No automatic PLAY/IRQ intervention, song EOF/seek or public MD2 adapter. */
Atari8MptResult atari8_mpt_md2_pcm_pair(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    const uint8_t external_bytes[2],bool repeat,Atari8MptMd2TimedPair *out);
/* Split the same pair immediately after its first D205 write. Initialize
 * boundary to zero; beginning over a pending half is rejected. Drain this
 * queue, then a caller may execute native PLAY (or a known delay), retaining
 * boundary. Resume rereads the current controller's drum/melody/DAC state
 * and consumes boundary only when its PCM queue also succeeds. It preserves
 * the first write already emitted even if PLAY retriggered/stopped a voice.
 * STOP may still have an in-flight second D205: repeat=false ends after its
 * RTS, not before that write. A pending half must be resumed before pair/begin
 * is used again. The caller preserves the original CPU register/flag context
 * around PLAY; no IRQ prologue, arbitrary-PC suspension or scheduling is
 * inferred. Refresh/addresses/bank must remain consistent; DAC base may change
 * with the copied volume row. NULL guest byte has the same idle-only resolver
 * as pair. All mutable objects/output/boundary must be disjoint; late failure
 * preserves boundary for retry and never commits only one side of the queue. */
Atari8MptResult atari8_mpt_md2_pcm_begin(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    const uint8_t *external_byte,Atari8MptMd2PairBoundary *boundary,
    Atari8MptMd2TimedHalf *out);
Atari8MptResult atari8_mpt_md2_pcm_resume(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    const uint8_t *external_byte,bool repeat,Atari8MptMd2PairBoundary *boundary,
    Atari8MptMd2TimedHalf *out);
#endif
