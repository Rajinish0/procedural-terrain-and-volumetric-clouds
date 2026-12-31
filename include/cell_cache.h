#ifndef CELL_CACHE_H
#define CELL_CACHE_H

#include <glm/glm.hpp>
#include <chrono>
#include <future>
#include <iterator>
#include <map>
#include <mutex>
#include <utility>

/*
Something that only depends on a cell and takes a while to make. Every one is made once, by the thread
that asks first, the others wait for it. What nobody has asked for since long is forgotten.
*/
template <typename T>
class CellCache{
public:
    explicit CellCache(size_t room = 260) :room(room) {}

    template <typename Make>
    T get(glm::ivec2 cell, Make make){
        std::promise<T> promise;
        std::shared_future<T> future;
        bool mine = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            auto it = entries.find({cell.x, cell.y});
            if (it == entries.end()){
                if (entries.size() > room) forget();
                it = entries.emplace(std::pair(cell.x, cell.y), Entry{promise.get_future().share(), 0}).first;
                mine = true;
            }
            it->second.used = ++counter;
            future = it->second.value;
        }
        if (mine) promise.set_value(make());
        return future.get();
    }

private:
    struct Entry{ std::shared_future<T> value; unsigned long long used; };
    void forget(){
        for (auto it = entries.begin(); it != entries.end();)
            it = it->second.used + 2000 < counter && it->second.value.wait_for(std::chrono::seconds(0)) == std::future_status::ready ? entries.erase(it) : std::next(it);
    }
    size_t room;
    std::mutex mutex;
    std::map<std::pair<int, int>, Entry> entries;
    unsigned long long counter = 0;
};

#endif
