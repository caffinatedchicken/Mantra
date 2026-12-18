// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "album_tags.h"
#include <cstdlib>
struct EditionTags {AlbumTags tags{};uint64_t offset=0;unsigned bytes=0;bool front=false;};
static void edition_tags(void *ctx,drflac_metadata *metadata){
    auto &e=*static_cast<EditionTags*>(ctx);
    album_tags(&e.tags,metadata);
    if(metadata->type!=DRFLAC_METADATA_BLOCK_TYPE_PICTURE)return;
    auto &p=metadata->data.picture;
    if(!p.pictureDataOffset || !p.pictureDataSize || p.pictureDataSize>16*1024*1024)return;
    if(!e.bytes || (!e.front && p.type==3)){
        e.offset=p.pictureDataOffset;e.bytes=p.pictureDataSize;e.front=p.type==3;
    }
}
static int positive_tag(const char *text){
    if(!*text)return 0;char *end=nullptr;long n=std::strtol(text,&end,10);
    return !*end && n>0 && n<=10000?(int)n:0;
}
