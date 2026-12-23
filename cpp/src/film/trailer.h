// ---------------------------------------------------------------------------
//  Films the trailer on the player's own computer: runs the game once for each
//  shot in trailer/shots.txt, then puts them together with titles and music.
// ---------------------------------------------------------------------------
#pragma once

#include <string>

namespace cityscape::trailer {

// `game` is the program itself, to be run again; `folder` holds the shot list.
// `only` films just that many shots, to try it out. Returns the program's exit code.
int film(const std::string& game, const std::string& folder, const std::string& to, int width, int height, int rate, const std::string& quality, int only);

} // namespace cityscape::trailer
