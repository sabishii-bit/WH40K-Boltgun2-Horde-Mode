#pragma once

#include <array>
#include <bitset>
#include <cstdint>

namespace bg {
// The input frame belongs to the focused game's UI thread. Retain only
// the down bits needed to distinguish a second press from a held button.
struct ResultsInput {
    using Keys = std::array<unsigned char,256>;
    using Pads = std::array<uint32_t,4>;
    enum State { inactive=0, released=1, held=2, pressed=3 };

    State sample(const Keys& keys,const Pads& pads) {
        bool changed=false,down=false;
        for (size_t i=1;i<keys.size();++i) {
            // Slate receives keyboard and mouse down events. Ignore lock
            // toggles and the duplicate virtual gamepad keys from Windows.
            if (i>=0xc3 && i<=0xda) continue;
            const bool now=(keys[i]&0x80)!=0;
            changed|=now && !previous[i];
            down|=now;
            previous[i]=now;
        }
        for (size_t i=0;i<pads.size();++i) {
            changed|=(pads[i]&~buttons[i])!=0;
            down|=pads[i]!=0;
        }
        buttons=pads;
        return changed ? pressed : down ? held : released;
    }
private:
    std::bitset<256> previous{};
    Pads buttons{};
};
}
