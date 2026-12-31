#include "audio_manager.h"
#include <chrono>
#include <iostream>

AudioManager::AudioManager()
    :currentPlaying(), isReady(false)
{
    this->isReady = this->initOpenAL();        
}

bool AudioManager::initOpenAL(){
    this->device = alcOpenDevice(nullptr);
    if (!this->device){
        std::cerr << "Failed to open OPENAL device" << std::endl;
        return false;
    }

    this->context = alcCreateContext(this->device, nullptr);
    if (!alcMakeContextCurrent(this->context)){
        std::cerr << "Failed to set context" << std::endl;
        return false;
    }

    if (alcIsExtensionPresent(this->device, "ALC_SOFT_device_clock"))
        getInteger64 = (LPALCGETINTEGER64VSOFT)alcGetProcAddress(this->device, "alcGetInteger64vSOFT");
    if (alIsExtensionPresent("AL_SOFT_source_start_delay"))
        playAtTime = (LPALSOURCEPLAYATTIMESOFT)alGetProcAddress("alSourcePlayAtTimeSOFT");
    if (alcIsExtensionPresent(this->device, "ALC_SOFT_pause_device")){
        pauseDevice = (LPALCDEVICEPAUSESOFT)alcGetProcAddress(this->device, "alcDevicePauseSOFT");
        resumeDevice = (LPALCDEVICERESUMESOFT)alcGetProcAddress(this->device, "alcDeviceResumeSOFT");
    }
    if (alcIsExtensionPresent(this->device, "ALC_SOFT_reopen_device"))
        reopenDevice = (LPALCREOPENDEVICESOFT)alcGetProcAddress(this->device, "alcReopenDeviceSOFT");
    if (reopenDevice && alcIsExtensionPresent(nullptr, "ALC_SOFT_system_events")){
        eventControl = (LPALCEVENTCONTROLSOFT)alcGetProcAddress(nullptr, "alcEventControlSOFT");
        eventCallback = (LPALCEVENTCALLBACKSOFT)alcGetProcAddress(nullptr, "alcEventCallbackSOFT");
        const ALCenum event = ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT;
        if (eventControl && eventCallback){
            eventCallback(deviceChanged, this);
            eventControl(1, &event, ALC_TRUE);
        }
    }
    return true;
}

// It isn't allowed to open the device in here
void ALC_APIENTRY AudioManager::deviceChanged(ALCenum event, ALCenum type, ALCdevice*, ALCsizei, const ALCchar*, void* self) ALC_API_NOEXCEPT17{
    if (event == ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT && type == ALC_PLAYBACK_DEVICE_SOFT)
        static_cast<AudioManager*>(self)->otherDevice = true;
}

void AudioManager::followDevice(){
    const auto time = std::chrono::steady_clock::now();
    if (!reopenDevice || time < nextCheck) return;
    nextCheck = time + std::chrono::milliseconds(500);
    ALCint connected = ALC_TRUE;
    alcGetIntegerv(this->device, ALC_CONNECTED, 1, &connected);
    if (!otherDevice.exchange(false) && connected) return;

    if (!reopenDevice(this->device, nullptr, nullptr)){
        otherDevice = true; // it isn't ready yet
        return;
    }
    // everything stops when the old device is gone
    for (const auto& [name, source] : loops){
        ALint state;
        alGetSourcei(*source, AL_SOURCE_STATE, &state);
        if (state != AL_PLAYING) alSourcePlay(*source);
    }
}

bool AudioManager::load(const std::string &filename, ALuint buffer){
    SF_INFO sfinfo;
    SNDFILE* sndfile = sf_open(filename.c_str(), SFM_READ, &sfinfo);
    if (!sndfile){
        std::cerr << "Failed to open audio file " << filename << std::endl;
        return false;
    }
    //im going to assume 16 bit format for now
    ALenum format;
    if (sfinfo.channels == 1){
        format = AL_FORMAT_MONO16;
    }
    else if (sfinfo.channels == 2){
        format = AL_FORMAT_STEREO16;
    }
    else{
        std::cerr << "unsupported num of channels in file " << filename << std::endl;
        sf_close(sndfile);
        return false;
    }

    // std::cout << "FRAMES: " << sfinfo.frames << std::endl;
    // std::cout << "samplerat: " << sfinfo.samplerate << std::endl;
    /*
    i could get the duration like this and delete it after that much time has passed
    sfinfo.frame / sfinfo.samplerate
    but what im doing rn is simpler
    */
    std::vector<ALshort> bufferData(sfinfo.frames * sfinfo.channels);
    sf_read_short(sndfile, bufferData.data(), bufferData.size());
    sf_close(sndfile);

    alBufferData(buffer, format, bufferData.data(), bufferData.size() * sizeof(ALshort), sfinfo.samplerate);
    return true;
}

void AudioManager::play2D(const std::string &filename, bool loop){

    if (!this->isReady){
        std::cerr << "Can't play audio; openAL was not initialized correctly" << std::endl;
        return;
    }
    ALuint *buffer = new ALuint;
    alGenBuffers(1, buffer);
    if (!load(filename, *buffer)){
        alDeleteBuffers(1, buffer);
        delete buffer;
        return;
    }

    ALuint *source = new ALuint;
    alGenSources(1, source);
    alSourcei(*source, AL_BUFFER, *buffer);
    alSourcei(*source, AL_LOOPING, loop ? AL_TRUE : AL_FALSE);

    currentPlaying.push_back( _buf_source_loop(buffer, source, loop) );

    if (loop) loops[filename] = source;

    alSourcePlay(*source);
}

// The clock of the sound card only moves when it needs the next few milliseconds of sound, so the real
// time is measured with the one of the computer
ALint64SOFT AudioManager::now(){
    const ALint64SOFT time = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    ALint64SOFT clock = 0;
    getInteger64(this->device, ALC_DEVICE_CLOCK_SOFT, 1, &clock);
    const ALint64SOFT offset = clock - time;
    if (offset > clockOffset || clockOffset - offset > 100000000) clockOffset = offset;
    else clockOffset -= 20000; // they don't run at exactly the same speed
    return time + clockOffset;
}

void AudioManager::playOnce(const std::string &filename, float volume, float pitch, float delay){
    if (!this->isReady) return;
    auto it = buffers.find(filename);
    if (it == buffers.end()){
        ALuint buffer;
        alGenBuffers(1, &buffer);
        if (!load(filename, buffer)){
            alDeleteBuffers(1, &buffer);
            buffer = 0; // it isn't tried again
        }
        it = buffers.emplace(filename, buffer).first;
    }
    if (!it->second) return;

    ALuint source;
    alGenSources(1, &source);
    alSourcei(source, AL_BUFFER, it->second);
    alSourcef(source, AL_GAIN, volume);
    alSourcef(source, AL_PITCH, pitch);
    playing.push_back(source);
    if (delay > 0.0f && playAtTime && getInteger64) playAtTime(source, now() + (ALint64SOFT)(delay * 1e9));
    else alSourcePlay(source);
}

void AudioManager::setLoop(const std::string &filename, float volume, float pitch){
    auto it = loops.find(filename);
    if (it == loops.end()) return;
    alSourcef(*it->second, AL_GAIN, volume);
    alSourcef(*it->second, AL_PITCH, pitch);
}

void AudioManager::setVolume(float volume){
    if (this->isReady) alListenerf(AL_GAIN, volume);
}

void AudioManager::setPaused(bool paused){
    if (!this->isReady || !pauseDevice || !resumeDevice || paused == this->paused) return;
    this->paused = paused;
    if (paused) pauseDevice(this->device);
    else resumeDevice(this->device);
}

void AudioManager::update(){
    if (this->isReady) followDevice();
    for (size_t i = 0; i < playing.size();){
        ALint state;
        alGetSourcei(playing[i], AL_SOURCE_STATE, &state);
        if (state != AL_STOPPED){ ++i; continue; }
        alDeleteSources(1, &playing[i]);
        playing[i] = playing.back();
        playing.pop_back();
    }
    auto it = currentPlaying.begin();
    ALint state;
    ALuint *source;
    ALuint *buffer;
    while (it != currentPlaying.end()){
        source = std::get<1>(*it);
        buffer = std::get<0>(*it);
        alGetSourcei(*source, AL_SOURCE_STATE, &state);
        if (state == AL_STOPPED && !std::get<2>(*it)){
            alSourcei(*source, AL_BUFFER, 0);
            alDeleteBuffers(1, buffer);
            alDeleteSources(1, source);
            delete source;
            delete buffer;
            it = currentPlaying.erase(it);
            continue;
        }
        else if (state == AL_STOPPED && std::get<2>(*it)){
            // alSourcePlay(*source);
        }
        ++it;
    }
}

AudioManager::~AudioManager(){
    if (eventCallback) eventCallback(nullptr, nullptr);
    for (ALuint source : playing) alDeleteSources(1, &source);
    for (const auto& [name, buffer] : buffers) if (buffer) alDeleteBuffers(1, &buffer);
    for (auto it = currentPlaying.begin(); it != currentPlaying.end(); ++it){
        ALuint* source = std::get<1>(*it);
        ALuint* buffer = std::get<0>(*it);


        ALint state;
        alGetSourcei(*source, AL_SOURCE_STATE, &state);
        if (state == AL_PLAYING) {
            alSourceStop(*source);
        }
        alSourcei(*source, AL_BUFFER, 0);
        alDeleteBuffers(1, buffer );
        alDeleteSources(1, source );

        delete buffer;
        delete source;
    }
    currentPlaying.clear();
    alcMakeContextCurrent(nullptr);
    alcDestroyContext(context);
    alcCloseDevice(device);
}

