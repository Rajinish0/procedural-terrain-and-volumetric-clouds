#ifndef AUDIO_MANAGER_ITRFC_H
#define AUDIO_MANAGER_ITRFC_H

#include <iostream>

class IAudioManager 
{
public:
    IAudioManager() = default;
    virtual ~IAudioManager() = default;
    
    virtual void play2D(const std::string &filename, bool loop = false) = 0;
    virtual void update() = 0;
    // volume and pitch: 1 is as recorded. It starts exactly that many seconds from now
    virtual void playOnce(const std::string &filename, float volume, float pitch, float delay = 0.0f) { play2D(filename); }
    // changes a sound that is playing in a loop, 1 is as recorded
    virtual void setLoop(const std::string &filename, float volume, float pitch) {}
    // of everything, 0..1
    virtual void setVolume(float volume) {}
    // everything stops where it is, and goes on later
    virtual void setPaused(bool paused) {}
};

#endif;