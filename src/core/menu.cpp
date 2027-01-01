#include "menu.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iostream>
#include <ft2build.h>
#include FT_FREETYPE_H

using glm::vec2;
using glm::vec4;

namespace {
    const vec4 PAPER(0.95f, 0.92f, 0.84f, 1.0f), PALE(0.95f, 0.92f, 0.84f, 0.62f), GOLD(0.95f, 0.72f, 0.25f, 1.0f), INK(0.075f, 0.058f, 0.050f, 0.90f), DARK(0.13f, 0.09f, 0.06f, 1.0f);
    constexpr int ATLAS = 1024;
}

// ------------------------------------------------------------------------- what is in it

void Menu::Page::toggle(const std::string& label, bool* value){
    rows.push_back({Row::TOGGLE, label, {}, [value]{ return *value ? 1.0f : 0.0f; }, [value](float v){ *value = v > 0.5f; }});
}

void Menu::Page::slider(const std::string& label, float* value, float from, float to, int digits){
    slider(label, from, to, [value]{ return *value; }, [value](float v){ *value = v; }, [digits](float v){
        char text[32];
        std::snprintf(text, sizeof(text), "%.*f", digits, v);
        return std::string(text);
    });
}

void Menu::Page::slider(const std::string& label, float from, float to, std::function<float()> get, std::function<void(float)> set, std::function<std::string(float)> text){
    rows.push_back({Row::SLIDER, label, {}, std::move(get), std::move(set), from, to, std::move(text)});
}

void Menu::Page::button(const std::string& label, std::function<void()> press, std::function<bool()> marked){
    rows.push_back({Row::BUTTON, label, {}, [marked]{ return marked && marked() ? 1.0f : 0.0f; }, [press](float){ press(); }});
}

void Menu::Page::line(const std::string& label, std::function<std::string()> text){
    rows.push_back({Row::LINE, label, {}, {}, {}, 0.0f, 1.0f, [text](float){ return text(); }});
}

Menu::Page& Menu::page(const std::string& name){
    for (Page& p : pages) if (p.name == name) return p;
    pages.emplace_back(name);
    return pages.back();
}

const std::string& Menu::getPage() const{
    static const std::string none;
    return pages.empty() ? none : pages[current].name;
}

std::vector<Menu::Row*> Menu::rowsShown(){
    std::vector<Row*> rows;
    if (!pages.empty()) for (Row& r : pages[current].rows) if (!r.shown || r.shown()) rows.push_back(&r);
    return rows;
}

// ------------------------------------------------------------------------- what he does

void Menu::show(bool open){
    this->open = open;
    dragged = -1;
    row = -1;
    tab = current;
    before = Mouse();
    before.down = true; // a button that is still held down doesn't press anything
}

float Menu::sliderAt(const Row& r) const{ return glm::clamp((r.get() - r.from) / (r.to - r.from), 0.0f, 1.0f); }

void Menu::change(Row& r, float steps){
    if (r.kind == Row::TOGGLE) r.set(steps > 0.0f ? 1.0f : 0.0f);
    else if (r.kind == Row::SLIDER) r.set(glm::mix(r.from, r.to, glm::clamp(sliderAt(r) + 0.05f * steps, 0.0f, 1.0f)));
}

void Menu::press(Key key){
    if (!open) return;
    const std::vector<Row*> rows = rowsShown();
    const int tabs = (int)(pages.size() + actions.size());
    if (tabs == 0) return;
    row = std::min(row, (int)rows.size() - 1);
    auto turn = [&](int by){
        current = (current + by + (int)pages.size()) % (int)pages.size();
        tab = current;
        row = -1;
    };
    // skips what is only to read
    auto next = [&](int from, int by){
        for (int i = from + by; i >= 0 && i < (int)rows.size(); i += by) if (rows[i]->kind != Row::LINE) return i;
        return from;
    };
    if (key == NEXT || key == BEFORE){ if (!pages.empty()) turn(key == NEXT ? 1 : -1); }
    else if (row < 0){ // on the left
        if (key == UP || key == DOWN){
            tab = (tab + (key == DOWN ? 1 : -1) + tabs) % tabs;
            if (tab < (int)pages.size()) current = tab;
        }
        else if (key == ENTER && tab >= (int)pages.size()){
            const auto press = actions[tab - pages.size()].press;
            press();
        }
        else if ((key == ENTER || key == MORE) && tab < (int)pages.size()) row = next(-1, 1);
    }
    else if (key == UP || key == DOWN) row = next(row, key == DOWN ? 1 : -1);
    else if (key == ENTER){
        Row& r = *rows[row];
        if (r.kind == Row::TOGGLE) r.set(1.0f - r.get());
        else if (r.kind == Row::BUTTON) r.set(1.0f);
    }
    else if (key == LESS && (rows[row]->kind == Row::BUTTON || rows[row]->kind == Row::LINE)) row = -1;
    else change(*rows[row], key == MORE ? 1.0f : -1.0f);
}

void Menu::point(Mouse mouse){
    if (!open) return;
    const bool moved = mouse.at != before.at, pressed = mouse.down && !before.down;
    before = mouse;
    if (!mouse.down) dragged = -1;
    const std::vector<Row*> rows = rowsShown();
    if (dragged >= 0 && dragged < (int)rows.size()){
        const vec4 t = trackOf(rowBox(dragged));
        Row& r = *rows[dragged];
        r.set(glm::mix(r.from, r.to, glm::clamp((mouse.at.x - t.x) / t.z, 0.0f, 1.0f)));
        return;
    }
    if (!moved && !pressed) return; // the keyboard has marked something else
    for (int i = 0; i < (int)(pages.size() + actions.size()); ++i){
        if (!isIn(mouse.at, tabBox(i))) continue;
        if (i >= (int)pages.size()){ tab = i; row = -1; }
        if (!pressed) return;
        row = -1;
        tab = i;
        if (i < (int)pages.size()) current = i;
        else {
            const auto press = actions[i - pages.size()].press;
            press();
        }
        return;
    }
    for (int i = 0; i < (int)rows.size(); ++i){
        const vec4 b = rowBox(i);
        if (!isIn(mouse.at, b) || rows[i]->kind == Row::LINE) continue;
        row = i;
        tab = current;
        if (!pressed) return;
        Row& r = *rows[i];
        if (r.kind == Row::TOGGLE) r.set(1.0f - r.get());
        else if (r.kind == Row::BUTTON) r.set(1.0f);
        else if (mouse.at.x > trackOf(b).x - 8.0f){
            dragged = i;
            before.at = vec2(-1.0f);
            point(mouse);
        }
        return;
    }
}

void Menu::readInput(GLFWwindow* window, float dt){
    auto down = [window](std::initializer_list<int> keys){ return std::any_of(keys.begin(), keys.end(), [window](int k){ return glfwGetKey(window, k) == GLFW_PRESS; }); };
    const bool menuKey = down({GLFW_KEY_M, GLFW_KEY_ESCAPE}), shift = down({GLFW_KEY_LEFT_SHIFT, GLFW_KEY_RIGHT_SHIFT});
    if (menuKey && !menuKeyDown){
        show(!open);
        if (open) glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL); // see ChaseCamera::readMouse
    }
    menuKeyDown = menuKey;
    const bool keys[KEYS] = {down({GLFW_KEY_UP, GLFW_KEY_W}), down({GLFW_KEY_DOWN, GLFW_KEY_S}), down({GLFW_KEY_LEFT, GLFW_KEY_A}), down({GLFW_KEY_RIGHT, GLFW_KEY_D}),
                             down({GLFW_KEY_ENTER, GLFW_KEY_KP_ENTER}), down({GLFW_KEY_TAB}) && !shift, down({GLFW_KEY_TAB}) && shift};
    held -= dt;
    for (int k = 0; k < KEYS; ++k){
        const bool first = keys[k] && !wasDown[k], again = keys[k] && held <= 0.0f && k <= MORE;
        wasDown[k] = keys[k];
        if (!open || (!first && !again)) continue;
        held = first ? 0.38f : 0.06f;
        press((Key)k);
    }
    if (!open) return;
    int height = 0, width = 0;
    glfwGetWindowSize(window, &width, &height); // the mouse is measured in these
    if (height <= 0) return;
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    point({vec2((float)x, (float)y) * 600.0f / (float)height, glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS});
}

// ------------------------------------------------------------------------- how it looks

vec4 Menu::rowBox(int i) const{ return {LEFT + TABS + 18.0f, TOP + ROW * i, WIDTH, ROW}; }

vec4 Menu::tabBox(int i) const{
    const int last = (int)(pages.size() + actions.size());
    const float y = i < (int)pages.size() ? TOP + (ROW + 3.0f) * i : 600.0f - 36.0f - (ROW + 3.0f) * (last - i);
    return {LEFT, y, TABS, ROW};
}

void Menu::loadFonts(float scale){
    fontScale = scale;
    FT_Library library;
    if (FT_Init_FreeType(&library)) return;
    std::vector<unsigned char> pixels(ATLAS * ATLAS, 0);
    int x = 1, y = 1, high = 0;
    const struct{ const char* file; float size; } fonts[FONTS] = {{"fonts/arial.ttf", 13.0f}, {"fonts/arialbd.ttf", 13.0f}, {"fonts/arialbd.ttf", 26.0f}};
    for (int f = 0; f < FONTS; ++f){
        letters[f].clear();
        FT_Face face;
        if (FT_New_Face(library, fonts[f].file, 0, &face)){ std::cerr << "Can't read " << fonts[f].file << std::endl; continue; }
        FT_Set_Pixel_Sizes(face, 0, (FT_UInt)std::lround(fonts[f].size * scale));
        for (int c = 32; c < 127; ++c){
            if (FT_Load_Char(face, c, FT_LOAD_RENDER)) continue;
            const FT_Bitmap& b = face->glyph->bitmap;
            const int w = (int)b.width, h = (int)b.rows;
            if (x + w + 1 >= ATLAS){ x = 1; y += high + 1; high = 0; }
            if (y + h + 1 >= ATLAS) break;
            for (int k = 0; k < h; ++k) std::copy(b.buffer + k * b.pitch, b.buffer + k * b.pitch + w, pixels.begin() + (y + k) * ATLAS + x);
            letters[f][(unsigned char)c] = {vec2(x, y), vec2(w, h), vec2(face->glyph->bitmap_left, -face->glyph->bitmap_top), face->glyph->advance.x / 64.0f};
            x += w + 1;
            high = std::max(high, h);
        }
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);
    if (!texture) glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS, ATLAS, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Menu::box(vec4 b, vec4 color, float radius){
    const vec2 half = 0.5f * vec2(b.z, b.w), middle = vec2(b) + half;
    for (vec2 c : {vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1)})
        corners.push_back({middle + c * (half + 1.0f), c * (half + 1.0f), half, color, radius});
}

float Menu::widthOf(const std::string& text, Font font) const{
    float width = 0.0f;
    for (unsigned char c : text) if (auto it = letters[font].find(c); it != letters[font].end()) width += it->second.advance;
    return width / fontScale;
}

void Menu::write(const std::string& text, float x, float y, Font font, vec4 color, float align){
    const auto h = letters[font].find('H');
    if (h == letters[font].end()) return;
    // whole pixels, otherwise it is blurred
    vec2 pen(std::round((x - align * widthOf(text, font)) * fontScale), std::round(y * fontScale + 0.5f * h->second.size.y));
    for (unsigned char c : text){
        const auto it = letters[font].find(c);
        if (it == letters[font].end()) continue;
        const Letter& l = it->second;
        for (vec2 k : {vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1)})
            corners.push_back({(pen + l.offset + k * l.size) / fontScale, (l.corner + k * l.size) / (float)ATLAS, vec2(0.0f), color, -1.0f});
        pen.x += l.advance;
    }
}

void Menu::draw(glm::ivec2 size){
    if (!open || size.x <= 0 || size.y <= 0) return;
    const float scale = (float)size.y / 600.0f, width = 600.0f * (float)size.x / (float)size.y;
    glActiveTexture(GL_TEXTURE0);
    if (scale != fontScale) loadFonts(scale);
    corners.clear();

    // --- darker behind it, the rest of the world can still be seen
    box({-4.0f, -4.0f, width + 8.0f, 608.0f}, {0.0f, 0.0f, 0.0f, 0.22f}, 0.0f);
    box({LEFT - 18.0f, 18.0f, TABS + WIDTH + 54.0f, 564.0f}, INK, 12.0f);
    write(pages.empty() ? "" : pages[current].name, rowBox(0).x + 10.0f, 56.0f, TITLE, PAPER);
    box({LEFT + TABS + 9.0f, TOP - 4.0f, 1.0f, 600.0f - 32.0f - TOP}, {0.95f, 0.92f, 0.84f, 0.16f}, 0.0f);

    for (int i = 0; i < (int)(pages.size() + actions.size()); ++i){
        const vec4 b = tabBox(i);
        const bool isPage = i < (int)pages.size(), here = isPage && i == current, marked = row < 0 && tab == i;
        if (marked) box(b, GOLD, 5.0f);
        else if (here) box(b, {0.95f, 0.92f, 0.84f, 0.16f}, 5.0f);
        write(isPage ? pages[i].name : actions[i - pages.size()].name, b.x + 10.0f, b.y + 0.5f * b.w, here || marked ? BOLD : BODY, marked ? DARK : here ? PAPER : PALE);
    }

    const std::vector<Row*> rows = rowsShown();
    for (int i = 0; i < (int)rows.size(); ++i){
        const Row& r = *rows[i];
        const vec4 b = rowBox(i);
        const float y = b.y + 0.5f * b.w, end = b.x + b.z - 10.0f;
        const bool marked = i == row;
        if (marked) box(b, {0.95f, 0.72f, 0.25f, 0.20f}, 5.0f);
        const vec4 color = marked ? PAPER : vec4(0.95f, 0.92f, 0.84f, 0.86f);
        if (r.kind == Row::LINE){
            write(r.label, b.x + 10.0f, y, BOLD, GOLD);
            write(r.text(0.0f), end, y, BODY, color, 1.0f);
            continue;
        }
        const float value = r.get();
        write(r.label, b.x + 10.0f, y, r.kind == Row::BUTTON && value > 0.5f ? BOLD : BODY, r.kind == Row::BUTTON && value > 0.5f ? GOLD : color);
        if (r.kind == Row::TOGGLE){
            const bool on = value > 0.5f;
            box({end - 28.0f, y - 7.0f, 28.0f, 14.0f}, on ? GOLD : vec4(0.95f, 0.92f, 0.84f, 0.24f), 7.0f);
            box({end - (on ? 13.0f : 27.0f), y - 6.0f, 12.0f, 12.0f}, on ? DARK : PAPER, 6.0f);
        }
        else if (r.kind == Row::SLIDER){
            const vec4 t = trackOf(b);
            const float at = sliderAt(r);
            box(t, {0.95f, 0.92f, 0.84f, 0.24f}, 2.0f);
            box({t.x, t.y, std::max(t.z * at, 4.0f), t.w}, GOLD, 2.0f);
            box({t.x + t.z * at - 6.0f, y - 6.0f, 12.0f, 12.0f}, marked ? GOLD : PAPER, 6.0f);
            write(r.text(value), end, y, BODY, color, 1.0f);
        }
        else if (value > 0.5f) write("here", end, y, BODY, GOLD, 1.0f);
        else if (marked) write("Enter", end, y, BODY, PALE, 1.0f);
    }

    if (!shader) shader = std::make_unique<Shader>("shaders/menu_v.glsl", "shaders/menu_f.glsl");
    if (!VAO){
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &buffer);
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        const struct{ int count; size_t offset; } parts[] = {{2, offsetof(Corner, at)}, {2, offsetof(Corner, local)}, {2, offsetof(Corner, size)}, {4, offsetof(Corner, color)}, {1, offsetof(Corner, radius)}};
        for (int i = 0; i < 5; ++i){
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, parts[i].count, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)parts[i].offset);
        }
    }
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader->use();
    shader->setMatrix("proj", glm::ortho(0.0f, width, 600.0f, 0.0f, -1.0f, 1.0f));
    shader->setInt("letters", 0);
    shader->setFloat("pixel", 1.0f / scale);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, corners.size() * sizeof(Corner), corners.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)corners.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

}

Menu::~Menu(){
    if (VAO) glDeleteVertexArrays(1, &VAO);
    if (buffer) glDeleteBuffers(1, &buffer);
    if (texture) glDeleteTextures(1, &texture);
}
