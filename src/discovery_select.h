/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "discovery.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <string>
#include <vector>
static bool discovery_match(const Edition &e,const DiscoveryFilter &f,const Roulette &r,int64_t now){
    const auto &h=e.history;
    if((f.library && e.library!=f.library) || (f.medium && e.medium!=f.medium) ||
       (f.year && e.year!=f.year) || (f.decade && e.year/10!=f.decade/10) ||
       (f.bits && e.bits!=(unsigned)f.bits) || (f.rate && e.rate!=(unsigned)f.rate) ||
       (f.genre>=0 && std::find(e.genres.begin(),e.genres.end(),f.genre)==e.genres.end()))return false;
    auto eq=[](const char *query,const std::string &value){return query && *query && fold(query)==fold(value);};
    if((f.artist && *f.artist && !eq(f.artist,e.artist)) || eq(f.exclude_artist,e.artist) ||
       eq(f.exclude_album,e.album) || eq(f.exclude_album,e.edition))return false;
    if(f.subgenre && *f.subgenre && std::none_of(e.genres.begin(),e.genres.end(),
        [&](int i){return eq(f.subgenre,r.genres[i]);}))return false;
    if((f.min_count>0 && h.plays<(unsigned)f.min_count) || (f.max_count>=0 && h.plays>(unsigned)f.max_count) ||
       (f.played_before && (!h.last_play || h.last_play>f.played_before)) ||
       (f.played_after && h.last_play<f.played_after) ||
       (f.exclude_played_since && h.last_play>=f.exclude_played_since) ||
       (f.exclude_drawn_since && h.last_draw>=f.exclude_drawn_since))return false;
    switch(f.mode){
    case D_NEVER:return !h.plays;
    case D_RARE:return h.plays<=2;
    case D_FORGOTTEN:return h.favourite && h.last_play && h.last_play<=now-90*86400;
    case D_ARTISTS:return !e.artist.empty();
    case D_DECADES:return e.year>=1000;
    case D_HIGH_RES:return e.bits>16 && e.rate>48000;
    case D_VINYL:return e.medium==D_RECORD;
    case D_COMPLETE:return e.complete;
    default:return f.mode==D_CLASSIC || f.mode==D_SURPRISE;
    }
}
int roulette_discover(const Roulette *r,const DiscoveryFilter *filter,int previous,int64_t now,unsigned *seed){
    if(!r || !filter || !seed)return -1;
    try{
        std::minstd_rand rng(*seed);
        if(filter->mode==D_CLASSIC){
            int candidate=-1,count=0;
            for(size_t i=0;i<r->albums.size();i++)
                if(discovery_match(r->albums[i],*filter,*r,now) && std::uniform_int_distribution<int>(1,++count)(rng)==1)candidate=(int)i;
            *seed=rng();return candidate;
        }
        struct Bucket {int picked=-1;double total=0,best=0;};
        std::map<std::string,Bucket> artists;
        std::map<int,Bucket> decades;
        std::uniform_real_distribution<double> uniform(0,1);
        auto consider=[&](Bucket &bucket,int i,double weight){
            bucket.total+=weight;bucket.best=std::max(bucket.best,weight);
            if(uniform(rng)*bucket.total<weight)bucket.picked=i;
        };
        bool allow_previous=false;
        for(size_t i=0;i<r->albums.size();i++){
            const auto &e=r->albums[i];
            if(!discovery_match(e,*filter,*r,now))continue;
            if((int)i==previous){allow_previous=true;continue;}
            double weight=1.0/(1.0+std::log1p((double)e.history.plays));
            if(e.history.last_draw && now-e.history.last_draw<86400)weight*=0.2;
            if(e.history.last_play && now-e.history.last_play<7*86400)weight*=0.5;
            if(previous>=0 && previous<(int)r->albums.size() && !e.artist.empty() &&
               fold(e.artist)==fold(r->albums[previous].artist))weight*=0.25;
            std::string group=fold(e.artist);
            if(filter->mode==D_DECADES)group=std::to_string(e.year/10)+"|"+group;
            consider(artists[group],(int)i,weight);
        }
        Bucket final;
        for(const auto &pair:artists){
            const auto &artist=pair.second;
            if(filter->mode==D_DECADES)consider(decades[r->albums[artist.picked].year/10],artist.picked,artist.best);
            else consider(final,artist.picked,artist.best);
        }
        for(const auto &pair:decades)consider(final,pair.second.picked,pair.second.best);
        *seed=rng();return final.picked<0 && allow_previous?previous:final.picked;
    }catch(...){return -1;}
}
