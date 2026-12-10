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
#endif
