// Short original SFX_UI cues only. Music and purge sounds use the game's
// native manager. This helper exits as soon as the mod releases its pipe.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xaudio2.h>
#include <wrl/client.h>
#include "package.hpp"
#include <array>

namespace bg {
namespace {
void check(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Cannot play Horde UI effect");
}
struct Audio {
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* output=nullptr;
    IXAudio2SourceVoice* voice=nullptr;
    ~Audio() {
        if (voice) voice->DestroyVoice();
        if (output) output->DestroyVoice();
    }
    void init() {
        check(XAudio2Create(engine.GetAddressOf()));
        check(engine->CreateMasteringVoice(&output));
    }
    void play(Bytes wav) {
        if (voice) { voice->DestroyVoice(); voice=nullptr; }
        if (wav.size()<=44 || read<uint32_t>(wav,40)!=wav.size()-44 || read<uint16_t>(wav,20)!=1)
            throw std::runtime_error("Unexpected UI audio layout");
        WAVEFORMATEX format{};
        std::memcpy(&format,wav.data()+20,16);
        check(engine->CreateSourceVoice(&voice,&format));
        XAUDIO2_BUFFER b{};
        b.Flags=XAUDIO2_END_OF_STREAM;
        b.AudioBytes=static_cast<UINT32>(wav.size()-44);
        b.pAudioData=wav.data()+44;
        check(voice->SubmitSourceBuffer(&b));
        check(voice->Start());
    }
};
}

int serve_effects(HANDLE pipe,const std::array<std::vector<uint8_t>,3>& cues) {
    check(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
    struct Apartment { ~Apartment(){ CoUninitialize(); } } com;
    Audio audio;
    audio.init();
    DWORD count=0;
    if (!WriteFile(pipe,"BGS1",4,&count,nullptr) || count!=4) return 1;
    // Each command is one byte plus the master/UI gain, 0 to 255.
    unsigned char msg[2];
    while (ReadFile(pipe,msg,1,&count,nullptr) && count==1) {
        if (!ReadFile(pipe,msg+1,1,&count,nullptr) || count!=1) break;
        check(audio.output->SetVolume(msg[1]/255.f));
        if (msg[0]>=1 && msg[0]<=3) audio.play(cues[msg[0]-1]);
        else if (msg[0]==4) audio.engine->StopEngine();
        else if (msg[0]==5) check(audio.engine->StartEngine());
        else if (msg[0]==6) {
            // Test query. Return the current voice's sample counter only.
            XAUDIO2_VOICE_STATE state{};
            if (audio.voice) audio.voice->GetState(&state);
            if (!WriteFile(pipe,&state.SamplesPlayed,8,&count,nullptr) || count!=8) break;
        } else if (msg[0]!=0) break;
    }
    return 0;
}
}
