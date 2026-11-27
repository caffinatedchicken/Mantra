/* Hold the old worker inside a scan, close its owner, then open a new scan. */
#include "../src/roulette.h"
#include <cassert>
#include <condition_variable>
#include <mutex>
#include <thread>
static std::mutex lock;
static std::condition_variable gate;
static bool entered=false,resume=false;
static int stall(){
    std::unique_lock<std::mutex> guard(lock);
    entered=true;gate.notify_all();
    gate.wait(guard,[]{return resume;});
    return 0;
}
int main(){
    Roulette *old=roulette_create();
    assert(roulette_root(old,L"."));
    roulette_retain(old);
    std::thread worker([old]{
        assert(roulette_scan(old,stall)==0);
        roulette_free(old);
    });
    {
        std::unique_lock<std::mutex> guard(lock);
        gate.wait(guard,[]{return entered;});
    }
    roulette_cancel(old);
    roulette_free(old);
    Roulette *fresh=roulette_create();
    assert(roulette_scan(fresh,nullptr)==1);
    roulette_free(fresh);
    {std::lock_guard<std::mutex> guard(lock);resume=true;}
    gate.notify_all();worker.join();
}
