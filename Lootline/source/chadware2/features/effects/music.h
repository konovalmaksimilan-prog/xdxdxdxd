#pragma once

#include <string>

// Music kit previews played by Lootline itself: the kit's own sound file read from the game's pak01 VPK
// (sounds/music/<kit>/<file>.vsnd_c - after its 800-byte resource header it's plain MP3) and played through Windows
// (MCI) at Lootline's volume. CS2's sound settings don't matter, and no other kit can answer instead (CS2's own preview
// played the equipped kit's music for some). One background thread: reading the VPK's index (once) and the file never
// stops the game.
namespace Music
{
    // Any thread: `kit` (items_game music "name", e.g. "austinwintory_01") and its file ("roundmvpanthem_01",
    // "mainmenu"...) - the last request wins. Volume 0 - 100.
    void Play(const std::string& kit, const std::string& file, int volume);
    void Stop();
    void SetVolume(int volume);
    // Unload: the music stops and the thread ends.
    void Shutdown();
}
