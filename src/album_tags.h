/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../third_party/dr_flac.h"
#include <string.h>
typedef struct { char artist[512], album[512]; int album_artist; } AlbumTags;
static void album_tags(void *context,drflac_metadata *m) {
    if(m->type!=DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT)return;
    AlbumTags *tags=context;
    drflac_vorbis_comment_iterator it;
    drflac_init_vorbis_comment_iterator(&it,m->data.vorbis_comment.commentCount,m->data.vorbis_comment.pComments);
    drflac_uint32 len;
    const char *comment;
    while((comment=drflac_next_vorbis_comment(&it,&len))){
        const char *eq=memchr(comment,'=',len);
        if(!eq)continue;
        size_t key=eq-comment, value=len-key-1;
        if(!value || value>=512)continue;
        const char *keys[]={"ALBUM","ARTIST","ALBUMARTIST"};
        char *fields[]={tags->album,tags->artist,tags->artist};
        for(unsigned i=0;i<3;i++){
            if(strlen(keys[i])!=key || (i==1 && tags->album_artist))continue;
            size_t j=0;
            while(j<key && (comment[j]==keys[i][j] || comment[j]==keys[i][j]+32))j++;
            if(j!=key)continue;
            memcpy(fields[i],eq+1,value);fields[i][value]=0;
            if(i==2)tags->album_artist=1;
        }
    }
}
