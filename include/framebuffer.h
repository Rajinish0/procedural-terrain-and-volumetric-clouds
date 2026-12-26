#ifndef FRAME_BUFFER_H
#define FRAME_BUFFER_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <iostream>
#include "engine_consts.h"

// A picture with colors and depth that can be drawn to
class FrameBuffer{
public:
    unsigned int FBO, textureId, depthTextureId;

    FrameBuffer(int width = REngine::WIDTH, int height = REngine::HEIGHT){
        glGenFramebuffers(1, &FBO);
        glGenTextures(1, &textureId);
        glGenTextures(1, &depthTextureId);
        for (unsigned int id : {textureId, depthTextureId}){
            glBindTexture(GL_TEXTURE_2D, id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
        resize(width, height);

        glBindFramebuffer(GL_FRAMEBUFFER, FBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textureId, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTextureId, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "ERROR::FRAMEBUFFER:: Framebuffer is not complete!" << std::endl;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    ~FrameBuffer(){
        glDeleteFramebuffers(1, &FBO);
        glDeleteTextures(1, &textureId);
        glDeleteTextures(1, &depthTextureId);
    }
    FrameBuffer(const FrameBuffer&) = delete;
    FrameBuffer& operator=(const FrameBuffer&) = delete;

    // forgets the picture, unless it already has this size
    void resize(int width, int height){
        if (width == this->width && height == this->height) return;
        this->width = width;
        this->height = height;
        glBindTexture(GL_TEXTURE_2D, textureId);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
        glBindTexture(GL_TEXTURE_2D, depthTextureId);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    int getWidth() const { return width; }
    int getHeight() const { return height; }

    // draws to all of it from now on, and clears it
    void Bind() const{
        glBindFramebuffer(GL_FRAMEBUFFER, FBO);
        glViewport(0, 0, width, height);
        glEnable(GL_DEPTH_TEST);
        glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void unBind() const{
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // copies color and depth, keeps this framebuffer bound
    void copyTo(const FrameBuffer& target) const{
        glBindFramebuffer(GL_READ_FRAMEBUFFER, FBO);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target.FBO);
        glBlitFramebuffer(0, 0, width, height, 0, 0, target.width, target.height,
                          GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, FBO);
    }

    void setClearColor(glm::vec4 color){
        this->clearColor = color;
    }

private:
    int width = 0, height = 0;
    glm::vec4 clearColor = glm::vec4(glm::vec3(0.1f), 1.0f);
};

#endif
