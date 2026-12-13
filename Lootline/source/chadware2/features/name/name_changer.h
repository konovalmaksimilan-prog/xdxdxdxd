#pragma once

#include <string>

// Misc -> Name: your in-game name - what everyone in the match sees - fixed or animated (scroll, typewriter, cycle).
// CS2 refuses "setinfo name" because the name convar isn't a userinfo one: while this is on its flags get that bit
// (engine2's "name" registration with flags 0x8080, | 0x200 - the trick from a UC post); off: your Steam name back, and
// a moment later the flags as they were.
namespace NameChanger
{
    // Render thread, every frame: the name for now (Config::menu.nameChanger / customName / nameAnimation /
    // nameInterval), sent through a console command when it changes.
    void Tick();

    // The menu: what's shown right now ("" = nothing sent), and whether the convar was found (false: a CS2 update
    // changed it - the switch does nothing).
    [[nodiscard]] std::string Current();
    [[nodiscard]] bool Available();

    // A name as CS2 takes it: no quotes, semicolons, backslashes or control characters (it goes into a command), at
    // most 32 characters.
    [[nodiscard]] std::string Clean(const std::string& name);
}
