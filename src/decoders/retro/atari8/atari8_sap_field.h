#ifndef ATARI8_SAP_FIELD_H
#define ATARI8_SAP_FIELD_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Strip horizontal separators only outside the argument. Keep the key
 * anchored and preserve spaces inside quoted metadata and TIME values. */
static inline size_t atari8_sap_field(const uint8_t *line, size_t len,
                                     const uint8_t **arg, size_t *size)
{
    size_t key=0;
    while (key<len && line[key]!=' ' && line[key]!='\t') ++key;
    size_t start=key;
    while (start<len && (line[start]==' ' || line[start]=='\t')) ++start;
    while (len>start && (line[len-1]==' ' || line[len-1]=='\t')) --len;
    *arg=line+start;
    *size=len-start;
    return key;
}
#endif
