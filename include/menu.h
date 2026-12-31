#ifndef MENU_H
#define MENU_H

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "shader.h"

/*
The menu of the game: pages on the left, and what can be changed on them next to it. Everybody adds their own
settings to a page. It works with the mouse and with the keyboard. Everything is measured on a screen that is
600 units high, from the top left corner. No OpenGL needed until draw.
*/
class Menu{
public:
    static constexpr float ROW = 25.0f, TOP = 92.0f, LEFT = 34.0f, TABS = 116.0f, WIDTH = 300.0f; // TABS and WIDTH: of the two columns

    enum Key {UP, DOWN, LESS, MORE, ENTER, NEXT, BEFORE, KEYS};
    struct Mouse{ glm::vec2 at = glm::vec2(-1.0f); bool down = false; };

    struct Row{
        enum Kind {TOGGLE, SLIDER, BUTTON, LINE} kind;
        std::string label;
        std::function<bool()> shown;                 // may be empty: always
        std::function<float()> get;                  // of a toggle: 0 or 1, of a button: 1 is marked
        std::function<void(float)> set;
        float from = 0.0f, to = 1.0f;
        std::function<std::string(float)> text;      // what is written behind it
    };
    class Page{
    public:
        Page(std::string name) :name(std::move(name)) {}
        void toggle(const std::string& label, bool* value);
        void slider(const std::string& label, float* value, float from, float to, int digits = 2);
        void slider(const std::string& label, float from, float to, std::function<float()> get, std::function<void(float)> set, std::function<std::string(float)> text);
        // marked: that is where he is already, may be empty
        void button(const std::string& label, std::function<void()> press, std::function<bool()> marked = {});
        // only to read
        void line(const std::string& label, std::function<std::string()> text);
        // for the last one that was added
        void onlyWhen(std::function<bool()> shown) { rows.back().shown = std::move(shown); }

        std::string name;
        std::vector<Row> rows;
    };

    ~Menu();
    Menu() = default;
    Menu(const Menu&) = delete;
    Menu& operator=(const Menu&) = delete;

    Page& page(const std::string& name); // makes it, when there is none
    // at the bottom on the left
    void action(const std::string& name, std::function<void()> press) { actions.push_back({name, std::move(press)}); }

    bool isOpen() const { return open; }
    void show(bool open);
    const std::string& getPage() const;

    // --- what he does. The window calls the other ones
    void readInput(GLFWwindow* window, float dt);
    void press(Key key);
    void point(Mouse mouse);

    // over the finished picture, size of the window in pixels
    void draw(glm::ivec2 size);

private:
    struct Action{ std::string name; std::function<void()> press; };
    struct Corner{ glm::vec2 at, local, size; glm::vec4 color; float radius; }; // radius < 0: a letter, local is in the texture
    struct Letter{ glm::vec2 corner, size, offset; float advance; };           // corner: in the texture. All of them in pixels
    enum Font {BODY, BOLD, TITLE, FONTS};

    std::vector<Row*> rowsShown();
    void change(Row& row, float steps);
    float sliderAt(const Row& row) const; // 0..1
    glm::vec4 rowBox(int i) const;        // x, y, width, height
    glm::vec4 tabBox(int i) const;        // the pages and then the actions
    static glm::vec4 trackOf(glm::vec4 row) { return {row.x + 142.0f, row.y + 0.5f * row.w - 2.0f, 100.0f, 4.0f}; }
    static bool isIn(glm::vec2 p, glm::vec4 box) { return p.x >= box.x && p.y >= box.y && p.x < box.x + box.z && p.y < box.y + box.w; }

    void loadFonts(float scale);
    void box(glm::vec4 at, glm::vec4 color, float radius);
    float widthOf(const std::string& text, Font font) const;
    // align: 0 begins there, 1 ends there. y: the middle of the line
    void write(const std::string& text, float x, float y, Font font, glm::vec4 color, float align = 0.0f);

    std::deque<Page> pages; // so that they stay where they are
    std::vector<Action> actions;
    bool open = false;
    int current = 0, row = 0;     // row -1: he is on the pages, keyboard only
    int tab = 0;                  // the action that is marked is after the pages
    int dragged = -1;             // the slider that he holds
    Mouse before;

    bool wasDown[KEYS] = {}, menuKeyDown = false;
    float held = 0.0f;            // seconds until a key that is held down counts again

    std::unique_ptr<Shader> shader;
    std::vector<Corner> corners;
    std::map<unsigned char, Letter> letters[FONTS];
    float fontScale = 0.0f;       // pixels per unit
    GLuint texture = 0, VAO = 0, buffer = 0;
};

#endif
