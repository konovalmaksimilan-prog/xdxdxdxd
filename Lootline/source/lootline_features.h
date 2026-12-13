#pragma once

// Features that can be left out of a build. Off: not in the build at all (and their folders stay out of the source
// zip - tools\release\pack_release.ps1 $unreleased). On: in the build.
//
// LOOTLINE_ONLINE - Lootline Online (features/online): Lootline players on one server see each other's gun skins,
// knife, gloves and agent over Steam's P2P. Released in Lootline 2 (2026-11-21).
#define LOOTLINE_ONLINE 1
