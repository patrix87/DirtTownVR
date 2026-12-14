// gamedata.h - changes to the game's own data as it loads it: the driver seat is held still.
#pragma once

namespace gamedata {

// Where the log lines go (any thread).
void setLogger(void (*sink)(const char *));

// At startup, before the game loads its vehicles: hooks the game's machine data reader so every vehicle's seat_travel
// reads 0. Driver seats ride on a spring (about 3 cm at 1.6 Hz) and the cockpit camera rides the seat, so the view
// bounced while driving. Logs what it found; nothing changes if the reader is not found.
void holdSeatsStill();

}  // namespace gamedata
