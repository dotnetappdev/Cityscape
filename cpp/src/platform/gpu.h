// ---------------------------------------------------------------------------
//  The graphics cards in this computer: which there are, which is in use, what
//  each is good for, and asking for a different one.
// ---------------------------------------------------------------------------
#pragma once

#include <string>
#include <vector>

namespace cityscape::gpu {

struct Card {
    std::string name;
    int  memoryMb = 0;                  // its own memory; 0 if not known
    bool builtIn = false;               // part of the processor
    std::string id;                     // for `prefer`
};

// Every card the system reports, best first. May be empty where there is no way to ask.
std::vector<Card> list();
// How hard a card by this name can be worked: 0 low to 3 ultra. Ultra from the
// GeForce RTX 30 series, Radeon RX 6000 series and their equals.
int  suits(const std::string& name);
// The entry in `cards` that the driver's own name for what it is running on refers to, or -1.
int  match(const std::vector<Card>& cards, const std::string& renderer);
// Asks the system to run this program on a card from the next start. An empty id
// leaves it to the system. False if this system has no way to ask.
bool prefer(const Card* card);
// Before the window opens: what has to be set each time on systems that work that way.
void applyPreference(const std::string& id);

} // namespace cityscape::gpu
