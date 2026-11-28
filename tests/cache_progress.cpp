// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/cache_progress.h"
#define DR_FLAC_IMPLEMENTATION
#include "../third_party/dr_flac.h"
#include <cassert>
#include <fstream>
#include <future>
#include <iterator>
#include <vector>

struct Input {
    std::vector<char> data;
    uint64_t pos = 0;
    CacheProgress progress;
};
static size_t read_bytes(void *p, void *out, size_t n) {
    auto &in = *static_cast<Input*>(p);
    n = std::min<uint64_t>(n, in.data.size() - in.pos);
    n = in.progress.readable(in.pos, n, []{return false;});
    memcpy(out, in.data.data() + in.pos, n);
    in.pos += n;
    return n;
}
static drflac_bool32 seek_bytes(void *p, int offset, drflac_seek_origin origin) {
    auto &in = *static_cast<Input*>(p);
    int64_t target = offset;
    if (origin == DRFLAC_SEEK_END) target += in.data.size();
    if (origin == DRFLAC_SEEK_CUR) target += in.pos;
    if (target < 0 || uint64_t(target) > in.data.size()) return false;
    in.pos = target;
    return true;
}
static drflac_bool32 tell(void *p, drflac_int64 *pos) {
    *pos = static_cast<Input*>(p)->pos;
    return true;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    Input in;
    std::ifstream file(argv[1],std::ios::binary);
    in.data.assign(std::istreambuf_iterator<char>(file), {});
    assert(in.data.size() > 262144);
    in.progress.publish(131072);
    std::promise<void> started;
    auto ready = started.get_future();
    auto playback = std::async(std::launch::async,[&]{
        auto f = drflac_open(read_bytes, seek_bytes, tell, &in, nullptr);
        auto ref = drflac_open_file(argv[1], nullptr);
        assert(f && ref && f->channels==ref->channels);
        std::vector<int32_t> actual(2048*f->channels), expected(actual.size());
        uint64_t total=0;
        while (auto n=drflac_read_pcm_frames_s32(f,2048,actual.data())) {
            assert(drflac_read_pcm_frames_s32(ref,2048,expected.data())==n);
            assert(std::equal(actual.begin(),actual.begin()+n*f->channels,expected.begin()));
            if(!total)started.set_value();
            total+=n;
        }
        assert(total==f->totalPCMFrameCount && total>2048);
        drflac_close(f);drflac_close(ref);
    });
    assert(ready.wait_for(std::chrono::seconds(4))==std::future_status::ready);
    assert(playback.wait_for(std::chrono::milliseconds(50))==std::future_status::timeout);
    in.progress.publish(in.data.size(),true);
    playback.get();
    CacheProgress short_transfer;
    short_transfer.publish(60,true);
    assert(short_transfer.readable(50,20,[]{return false;})==10);
    assert(short_transfer.readable(80,20,[]{return false;})==0);
    CacheProgress cancelled;
    assert(cancelled.readable(0,20,[]{return true;})==0);
}
