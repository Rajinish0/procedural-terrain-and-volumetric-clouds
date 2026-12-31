#include "savegame.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

bool Savegame::read(const std::string& file){
    std::ifstream in(file);
    std::string word;
    int version = 0;
    if (!(in >> word >> version) || word != "horses" || version != 1) return false;
    Savegame loaded;
    while (in >> word){
        std::pair<int, int> cell;
        if (word != "home" || !(in >> cell.first >> cell.second)) return false;
        loaded.herds.push_back(cell);
    }
    *this = loaded;
    return true;
}

bool Savegame::write(const std::string& file) const{
    const std::string fresh = file + ".new";
    {
        std::ofstream out(fresh);
        out << "horses 1\n";
        for (const auto& [x, y] : herds) out << "home " << x << " " << y << "\n";
        out.flush();
        if (!out) return false;
    }
    std::error_code error;
    std::filesystem::rename(fresh, file, error); // replaces the old one
    return !error;
}
