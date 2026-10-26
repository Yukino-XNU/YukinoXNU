#include <lk/xnu_frame_refs.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <mutex>
#include <thread>
static std::atomic<unsigned> alive{0},destroyed{0};
struct Surface {
    std::atomic<unsigned> refs{1};
    unsigned value;
    explicit Surface(unsigned n):value(n){++alive;}
    void retain(){assert(refs.fetch_add(1)>0);}
    void release(){unsigned old=refs.fetch_sub(1);assert(old);if(old==1){--alive;++destroyed;delete this;}}
};
using Frame=YukinoFrameRefs<Surface,4>;
int main()
{
    Surface *slots[4]={};
    {
        Frame incoming;incoming.adopt(0,new Surface(42));incoming.exchange(slots);
    }
    {
        Frame drawing;drawing.snapshot(slots);
        {Frame replacement;replacement.exchange(slots);} /* Producer and table dropped the old frame. */
        assert(alive==1 && drawing[0]->value==42); /* Still valid across the delayed display. */
    }
    assert(!alive);
    std::mutex lock;
    std::atomic<bool> done{false};
    std::thread producer([&]{
        for(unsigned n=1;n<=20000;++n){
            Frame incoming;incoming.adopt(n%4,new Surface(n));
            {std::lock_guard<std::mutex> held(lock);incoming.exchange(slots);}
        }
        done=true;
    });
    std::thread consumer([&]{
        do{
            Frame drawing;
            {std::lock_guard<std::mutex> held(lock);drawing.snapshot(slots);}
            for(unsigned i=0;i<4;++i)if(drawing[i])assert(drawing[i]->value && drawing[i]->refs>0);
        }while(!done);
    });
    producer.join();consumer.join();{Frame empty;empty.exchange(slots);}
    assert(!alive && destroyed==20001);
    puts("Frame references: delayed presentation, superseded frame and 20000 concurrent scene changes passed");
}
