#ifndef SAVEGAME_H
#define SAVEGAME_H

#include <string>
#include <utility>
#include <vector>

// What the game remembers when it is closed. A small text file, without it the story begins again
struct Savegame{
    std::vector<std::pair<int, int>> herds; // that are at home, see Herds::getSettled

    bool read(const std::string& file);        // false when there is none or it can't be read, then nothing changes
    bool write(const std::string& file) const; // the old one stays when something goes wrong
};

#endif
