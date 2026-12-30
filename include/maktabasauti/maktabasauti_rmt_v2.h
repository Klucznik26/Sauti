#ifndef MAKTABASAUTI_RMT_V2_H
#define MAKTABASAUTI_RMT_V2_H
#include "maktabasauti.h"
#ifdef __cplusplus
extern "C" {
#endif

/* tag is four ASCII bytes (three letters and a version digit), not terminated.
 * Both spans borrow the immutable input. offset locates payload in that input.
 * A zero length is valid. Return OK to continue, any other result to stop. */
typedef maktabasauti_result_t (MAKTABASAUTI_CALL *maktabasauti_rmt_v2_visitor_t)(
    void *user, const uint8_t tag[4], size_t offset,
    const uint8_t *payload, size_t length);

/* Validate the entire draft v2 container before visiting typed extensions
 * synchronously in file order, including duplicates and unknown types.
 * Input must remain unchanged throughout the call. Empty lists return OK.
 * Visitor errors are returned unchanged. No allocation, playback, execution
 * or interpretation of PLR/TUN data. Success does not imply playability. */
MAKTABASAUTI_API maktabasauti_result_t MAKTABASAUTI_CALL
maktabasauti_rmt_v2_visit_extensions(const uint8_t *data, size_t size,
    maktabasauti_rmt_v2_visitor_t visitor, void *user);

#ifdef __cplusplus
}
#endif
#endif
