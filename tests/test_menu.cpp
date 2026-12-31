#include <gtest/gtest.h>
#include "menu.h"

namespace {
    class MenuTest : public ::testing::Test{
    protected:
        Menu menu;
        bool trees = true, rocks = false;
        float fog = 0.5f;
        int sailed = 0, left = 0;

        void SetUp() override {
            Menu::Page& first = menu.page("First");
            first.line("Only to read", []{ return std::string("text"); });
            first.toggle("Trees", &trees);
            first.slider("Fog", &fog, 0.0f, 2.0f);
            first.button("Sail", [this]{ ++sailed; menu.show(false); });
            Menu::Page& second = menu.page("Second");
            second.toggle("Rocks", &rocks);
            second.onlyWhen([this]{ return trees; });
            second.slider("More fog", &fog, 0.0f, 2.0f);
            menu.action("Leave", [this]{ ++left; });
            menu.show(true);
            menu.point({{-1.0f, -1.0f}, false});
        }
        static glm::vec2 row(int i, float x = 60.0f){ return {Menu::LEFT + Menu::TABS + 18.0f + x, Menu::TOP + Menu::ROW * (i + 0.5f)}; }
        void click(glm::vec2 at){ menu.point({at, false}); menu.point({at, true}); menu.point({at, false}); }
    };
}

TEST_F(MenuTest, ThePageIsMadeOnlyOnce){
    EXPECT_EQ(&menu.page("First"), &menu.page("First"));
    EXPECT_EQ(menu.page("First").rows.size(), 4u);
}

TEST_F(MenuTest, NothingHappensWhileItIsClosed){
    menu.show(false);
    click(row(1));
    menu.press(Menu::ENTER);
    EXPECT_TRUE(trees);
    EXPECT_FALSE(menu.isOpen());
}

TEST_F(MenuTest, TheMouseSwitches){
    click(row(1));
    EXPECT_FALSE(trees);
    click(row(1));
    EXPECT_TRUE(trees);
    click(row(3));
    EXPECT_EQ(sailed, 1);
    EXPECT_FALSE(menu.isOpen());
}

TEST_F(MenuTest, TheMouseDragsASlider){
    menu.point({row(2, 142.0f), false});
    menu.point({row(2, 142.0f), true});
    EXPECT_NEAR(fog, 0.0f, 0.02f);
    menu.point({row(2, 192.0f) + glm::vec2(0.0f, 70.0f), true}); // it may leave the row
    EXPECT_NEAR(fog, 1.0f, 0.02f);
    menu.point({row(2, 900.0f), true});
    EXPECT_FLOAT_EQ(fog, 2.0f);
    menu.point({row(2, 900.0f), false});
    menu.point({row(2, 150.0f), false});
    EXPECT_FLOAT_EQ(fog, 2.0f);
}

TEST_F(MenuTest, AButtonThatWasAlreadyDownDoesNothing){
    menu.show(false);
    menu.show(true);
    menu.point({row(1), true});
    EXPECT_TRUE(trees);
}

TEST_F(MenuTest, TheKeyboardReachesEverything){
    menu.press(Menu::ENTER); // to the settings, past what is only to read
    menu.press(Menu::ENTER);
    EXPECT_FALSE(trees);
    menu.press(Menu::DOWN);
    menu.press(Menu::MORE);
    EXPECT_NEAR(fog, 0.6f, 1e-4f);
    menu.press(Menu::LESS);
    menu.press(Menu::LESS);
    EXPECT_NEAR(fog, 0.4f, 1e-4f);
    menu.press(Menu::DOWN);
    menu.press(Menu::LESS); // back to the pages
    menu.press(Menu::DOWN);
    EXPECT_EQ(menu.getPage(), "Second");
    menu.press(Menu::DOWN);
    menu.press(Menu::ENTER);
    EXPECT_EQ(left, 1);
    menu.press(Menu::NEXT);
    EXPECT_EQ(menu.getPage(), "First");
}

TEST_F(MenuTest, HiddenRowsLeaveNoGap){
    menu.press(Menu::NEXT);
    trees = false;
    fog = 2.0f;
    click(row(0, 142.0f)); // now the slider is the first one
    EXPECT_FALSE(rocks);
    EXPECT_NEAR(fog, 0.0f, 0.02f);
}
