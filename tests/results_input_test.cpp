#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include "results_input.hpp"
#include <iostream>

int main() {
    using Input=bg::ResultsInput;
    Input input;
    Input::Keys keys{};
    Input::Pads pads{};
    const auto expect=[&](Input::State wanted) {
        if (input.sample(keys,pads)!=wanted) throw "Unexpected results input";
    };
    try {
        // Caps Lock toggled on is not a press. Neither are repeated polls.
        keys[VK_CAPITAL]=1;
        expect(Input::released);
        for (int key:{VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2,
                     VK_RETURN,VK_SPACE,VK_ESCAPE,int('F')}) {
            keys[key]=0x80;
            expect(Input::pressed);
            expect(Input::held);
            keys[key]=0;
            expect(Input::released);
        }
        // A movement key held through death must not mask another input.
        keys['W']=0x80;
        expect(Input::pressed);
        keys[VK_LBUTTON]=0x80;
        expect(Input::pressed);
        keys[VK_LBUTTON]=0;
        expect(Input::held);
        pads[2]=XINPUT_GAMEPAD_A;
        expect(Input::pressed);
        expect(Input::held);
        pads[2]|=XINPUT_GAMEPAD_B;
        expect(Input::pressed);
        pads[2]=0;
        expect(Input::held);
        keys['W']=0;
        expect(Input::released);
    } catch (const char* message) {
        std::cerr<<message<<'\n';
        return 1;
    }
}
