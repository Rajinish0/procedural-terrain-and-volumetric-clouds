#include <gtest/gtest.h>
#include <framebuffer.h>
#include "empty_context.h"

// Test suite
class FrameBufferTest : public EmptyContext {};
    
// Test 1: Check if framebuffer initializes without errors
TEST_F(FrameBufferTest, InitializesCorrectly) {
    FrameBuffer fb;
    EXPECT_NE(fb.FBO, 0);
    EXPECT_NE(fb.textureId, 0);
    EXPECT_NE(fb.depthTextureId, 0);
}

// Test 2: Framebuffer should be complete after construction
TEST_F(FrameBufferTest, FramebufferCompleteness) {
    FrameBuffer fb;
    fb.Bind();
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    EXPECT_EQ(status, GL_FRAMEBUFFER_COMPLETE);
    fb.unBind();
}

// Test 3: Clear color should be settable
TEST_F(FrameBufferTest, ClearColorChange) {
    FrameBuffer fb;
    glm::vec4 newColor(0.5f, 0.2f, 0.7f, 1.0f);
    fb.setClearColor(newColor);

    // Bind and force clear to test if OpenGL accepted the value
    fb.Bind();

    GLfloat clearColor[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
    
    EXPECT_FLOAT_EQ(clearColor[0], newColor.r);
    EXPECT_FLOAT_EQ(clearColor[1], newColor.g);
    EXPECT_FLOAT_EQ(clearColor[2], newColor.b);
    EXPECT_FLOAT_EQ(clearColor[3], newColor.a);

    fb.unBind();
}

TEST_F(FrameBufferTest, ChangesItsSize) {
    FrameBuffer fb(64, 48), other(10, 10);
    auto widthOf = [](unsigned int texture) {
        int w = 0;
        glBindTexture(GL_TEXTURE_2D, texture);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
        return w;
    };
    EXPECT_EQ(widthOf(fb.textureId), 64);
    fb.resize(131, 77); // odd sizes happen while the border of the window is dragged
    EXPECT_EQ(fb.getWidth(), 131);
    EXPECT_EQ(fb.getHeight(), 77);
    EXPECT_EQ(widthOf(fb.textureId), 131);
    EXPECT_EQ(widthOf(fb.depthTextureId), 131);

    fb.setClearColor(glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    fb.Bind();
    EXPECT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
    int viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    EXPECT_EQ(viewport[2], 131);
    EXPECT_EQ(viewport[3], 77);

    // the copy reaches the last corner
    other.resize(131, 77);
    fb.copyTo(other);
    glBindFramebuffer(GL_FRAMEBUFFER, other.FBO);
    float color[4] = {};
    glReadPixels(130, 76, 1, 1, GL_RGBA, GL_FLOAT, color);
    EXPECT_FLOAT_EQ(color[0], 1.0f);
    EXPECT_FLOAT_EQ(color[1], 0.0f);
    fb.unBind();
    EXPECT_EQ(glGetError(), (GLenum)GL_NO_ERROR);
}
