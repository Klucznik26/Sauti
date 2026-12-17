#ifndef ATARI8_MPT_SELECTION_TAGS_H
#define ATARI8_MPT_SELECTION_TAGS_H
#include "atari8_mpt.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <string.h>

/* Owned numeric metadata. No module pointers survive opening. A legacy raw
 * entry may remain playable even when structural discovery is unsupported. */
typedef struct {
    unsigned start,count,index;
    bool known,has_index;
} Atari8MptSelectionTags;
static inline Atari8MptSelectionTags atari8_mpt_selection_tags(const Atari8Mpt *module,unsigned start)
{
    Atari8MptSelectionTags tags={0};
    tags.start=start;
    Atari8MptSongs songs;
    if(atari8_mpt_songs(module,&songs)==ATARI8_MPT_OK){
        tags.known=true;tags.count=songs.count;
        for(unsigned i=0;i<songs.count;++i)if(songs.positions[i]==start){
            tags.index=i;tags.has_index=true;break;
        }
    }
    return tags;
}
static inline maktabasauti_result_t atari8_mpt_selection_tag(const Atari8MptSelectionTags *tags,
    const char *key,char *buffer,size_t cap,size_t *needed)
{
    if(!tags||!key)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    unsigned value;
    if(!strcmp(key,"mpt.start_position"))value=tags->start;
    else if(!strcmp(key,"mpt.songs")||!strcmp(key,"mpt.subsong")){
        if(!tags->known)return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        if(!strcmp(key,"mpt.songs"))value=tags->count;
        else{
            if(!tags->has_index)return MAKTABASAUTI_E_OUT_OF_RANGE;
            value=tags->index;
        }
    }else return MAKTABASAUTI_E_OUT_OF_RANGE;
    char text[4];size_t at=sizeof text;
    text[--at]=0;
    do{text[--at]=(char)('0'+value%10);value/=10;}while(value);
    size_t size=sizeof text-at;
    if(needed)*needed=size;
    if(!buffer||cap<size)return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buffer,text+at,size);return MAKTABASAUTI_OK;
}
#endif
