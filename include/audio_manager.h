#ifndef AUDIO_MGR_H
#define AUDIO_MGR_H

#include "AL/al.h"
#include "AL/alc.h"
#include "AL/alext.h"
#include "sndfile.h"
#include <map>
#include <tuple>
#include <string>
#include <vector>
#include <interfaces/audio_manager_interface.h>

typedef std::tuple<ALuint*, ALuint*, bool> _buf_source_loop;

/*
    SNDFILE has some serious problems loading mp3 files
    so this only works with .wav for now
*/

class AudioManager : public IAudioManager
{
public:
    AudioManager();
    ~AudioManager();

    bool isReady;
    void play2D(const std::string &filename, bool loop = false) override;
    void playOnce(const std::string &filename, float volume, float pitch, float delay = 0.0f) override;
    void update() override;
    void setLoop(const std::string &filename, float volume, float pitch) override;

private:
    ALCdevice* device = nullptr;
    ALCcontext* context = nullptr;
    bool initOpenAL();
    std::vector<_buf_source_loop> currentPlaying;
    std::map<std::string, ALuint*> loops; // the sources of the endless sounds

    static bool load(const std::string &filename, ALuint buffer);
    ALint64SOFT now(); // the clock of the sound card, nanoseconds
    std::map<std::string, ALuint> buffers; // short sounds stay in memory
    std::vector<ALuint> playing;           // their sources
    ALint64SOFT clockOffset = 0;
    LPALCGETINTEGER64VSOFT getInteger64 = nullptr;
    LPALSOURCEPLAYATTIMESOFT playAtTime = nullptr;
};


#endif
