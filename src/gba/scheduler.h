#pragma once
#include <queue>
#include <optional>
#include "arm/bus_types.h"

namespace gba{
    class Bus;

    enum EventType{
        EVENT_None,
        EVENT_DmaTransfer,
        EVENT_APU_PSG,
        EVENT_APU_LengthCounters,
        EVENT_APU_Sweep,
        EVENT_APU_Envelopes,
        EVENT_PPU_HBLANK,
        EVENT_PPU_VBLANK,
        EVENT_PPU_IncrementScanline,
        EVENT_TimerOverflow,
    };

    template<typename T>
    struct Event{
        // size_t ist 32 bit in emscripten!
        uint64_t timePoint;
        T type;

        union{

            int index;

        } args;

        auto operator<=>(const Event<T> &b) const{
            return b.timePoint <=> timePoint;
        };
    };

    template<typename T, typename B>
    class Scheduler{
        std::priority_queue<Event<T>> heap;
        uint64_t time = 0;
        std::optional<Event<T>> next = {};
        B* bus;
        uint64_t nextEventAt = 0;

        void handleEvent();
        inline void setNextEventTime(){
            if(!heap.empty())
                nextEventAt = heap.top().timePoint;
        };

        public:
        Scheduler(B* bus) : bus(bus){};
        void init();
        inline void increaseTime(){
            if(time >= nextEventAt){
                clock();
            }
            time++;
        };
        // für batching
        inline void increaseTimeBy(const uint64_t count){
            time+=count;
        };
        // für batching
        inline void handleDueEvents(){
            if(time >= nextEventAt){
                clock();
            }
        }
        bool cpuBlocked = false;
        inline void scheduleEvent(Event<T> e){
            e.timePoint += time;
            heap.push(e);
            setNextEventTime();
        };
        inline uint64_t getNextEventAt() const{
            return nextEventAt;
        }
        inline void clock(){
            bool tryAgain = false;
            do{
                tryAgain = false;
                if(!heap.empty())
                    next = heap.top();
                if(next.has_value() && time >= next.value().timePoint){
                    heap.pop();
                    handleEvent();
                    setNextEventTime();
                    next = {};
                    tryAgain = true;
                }
                if(!next.has_value() && !heap.empty()){
                    next = heap.top();
                }
            } while (tryAgain);
        };
    };
}