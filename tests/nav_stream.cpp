// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/nav_ref.h"
#include "../src/stream_window.h"
#define DR_FLAC_IMPLEMENTATION
#include "../third_party/dr_flac.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>
struct Fake{
    StreamWindow w;
    std::vector<unsigned char> bytes;
    size_t net=0;
    size_t receive(unsigned char *p,size_t n){
        size_t count=std::min({bytes.size()-net,n,size_t(517)});
        std::copy_n(bytes.data()+net,count,p);net+=count;return count;
    }
};
static size_t read_fake(void *p,void *out,size_t n){
    auto &s=*(Fake*)p;return s.w.read(out,n,[&](auto d,auto k){return s.receive(d,k);});
}
static drflac_bool32 seek_fake(void *p,int off,drflac_seek_origin origin){
    auto &s=*(Fake*)p;int64_t to=(origin==DRFLAC_SEEK_SET?0:(int64_t)s.w.pos)+off;
    return origin!=DRFLAC_SEEK_END && to>=0 && s.w.seek(to,[&](auto d,auto n){return s.receive(d,n);},[&]{s.net=0;return true;});
}
static drflac_bool32 tell_fake(void *p,drflac_int64 *v){*v=((Fake*)p)->w.pos;return true;}
int main(int argc,char **argv){
    assert(argc==2);NavRef ref;
    assert(nav_ref(L"nav://{12345678-1234-1234-1234-123456789abc}/6162\\01.flac",ref) && ref.id=="ab");
    assert(!nav_ref(L"nav://example.org/file.flac",ref));
    Fake s;std::ifstream f(argv[1],std::ios::binary);s.bytes.assign(std::istreambuf_iterator<char>(f),{});
    auto disk=drflac_open_file(argv[1],nullptr),net=drflac_open(read_fake,seek_fake,tell_fake,&s,nullptr);
    assert(net && disk && disk->sampleRate==net->sampleRate && disk->bitsPerSample==net->bitsPerSample);
    std::vector<int32_t>a(1024*disk->channels),b(a.size());
    size_t frames=0,n;
    do{n=drflac_read_pcm_frames_s32(disk,1024,a.data());assert(n==drflac_read_pcm_frames_s32(net,1024,b.data()));assert(a==b);frames+=n;}while(n);
    assert(frames && frames==net->totalPCMFrameCount);
    assert(drflac_seek_to_pcm_frame(net,frames/2) && drflac_seek_to_pcm_frame(disk,frames/2));
    assert(drflac_read_pcm_frames_s32(net,1024,a.data())==drflac_read_pcm_frames_s32(disk,1024,b.data()) && a==b);
    drflac_close(net);drflac_close(disk);
}
