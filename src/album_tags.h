/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../third_party/dr_flac.h"
#include <string.h>
typedef struct { char artist[512], album[512], genre[512], medium[512],title[512],track_artist[512]; char date[512],subgenre[512],track_total[512],track_number[512],disc_total[512]; int album_artist; } AlbumTags;
static void album_tags(void *context,drflac_metadata *m) {
    if(m->type!=DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT)return;
    AlbumTags *tags=(AlbumTags*)context;
    drflac_vorbis_comment_iterator it;
    drflac_init_vorbis_comment_iterator(&it,m->data.vorbis_comment.commentCount,m->data.vorbis_comment.pComments);
    drflac_uint32 len;
    const char *comment;
    while((comment=drflac_next_vorbis_comment(&it,&len))){
        const char *eq=(const char*)memchr(comment,'=',len);
        if(!eq)continue;
        size_t key=eq-comment, value=len-key-1;
        if(!value || value>=512)continue;
        const char *keys[]={"ALBUM","ARTIST","ALBUMARTIST","GENRE","MEDIA","MEDIATYPE","SOURCEMEDIA","SOURCE","TITLE","DATE","SUBGENRE","TRACKTOTAL","TOTALTRACKS","TRACKNUMBER","DISCTOTAL","TOTALDISCS"};
        char *fields[]={tags->album,tags->artist,tags->artist,tags->genre,tags->medium,tags->medium,tags->medium,tags->medium,tags->title,tags->date,tags->subgenre,tags->track_total,tags->track_total,tags->track_number,tags->disc_total,tags->disc_total};
        for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++){
            if(strlen(keys[i])!=key)continue;
            size_t j=0;
            while(j<key && (comment[j]==keys[i][j] || comment[j]==keys[i][j]+32))j++;
            if(j!=key)continue;
            if(i==1){memcpy(tags->track_artist,eq+1,value);tags->track_artist[value]=0;if(tags->album_artist)continue;}
            if(i==3 && *tags->genre){
                size_t used=strlen(tags->genre);
                if(used+1+value>=sizeof(tags->genre))continue;
                tags->genre[used]=';';fields[i]+=used+1;
            }
            memcpy(fields[i],eq+1,value);fields[i][value]=0;
            if(i==2)tags->album_artist=1;
        }
    }
}
