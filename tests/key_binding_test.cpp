#include "../src/key_binding.h"
#include <cassert>

int main()
{
    using namespace custom_fields;
    KeyBinding key{};
    assert(ParseKeyBinding(" cTrL + o ", key) && key.key == 'O' && key.ctrl && !key.alt);
    assert(ParseKeyBinding("alt+CTRL+f12", key) && key.key == 123 && key.ctrl && key.alt);
    assert(ParseKeyBinding("0", key) && key.key == '0');
    assert(ParseKeyBinding("119", key) && key.key == 119 && !key.ctrl);
    assert(ParseKeyBinding("ctrl", key) && key.key == 0x11 && key.ctrl);
    assert(ParseKeyBinding("alt", key) && key.key == 0x12 && key.alt);
    assert(ParseKeyBinding("CTRL+ALT", key) && key.ctrl && key.alt);
    for (auto invalid : {"", "CTRL+", "F13", "F0", "A+B", "CTRL+CTRL+O", "SHIFT+O"})
        assert(!ParseKeyBinding(invalid, key));
}
