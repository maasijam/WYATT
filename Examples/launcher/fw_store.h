// WYATT launcher - firmware files: folder /firmware on the SD card and the internal copy of the last one used
#pragma once
#include "daisy_wyatt.h"
#include "fw_image.h"

namespace store {

static constexpr const char* kDir      = "/firmware";
static constexpr int         kMaxFiles = 32;

struct Entry {
    char     name[fw::kNameLen]; // file name
    uint32_t size;
    bool     internal;           // copy in the QSPI flash, not on the card
};

typedef void (*Progress)(const char* text, int percent);

void Init(daisy::QSPIHandle& qspi);  // reads the header of the internal copy
void Scan();                         // mounts the card and rebuilds the list (also after changing the card)

int          Count();
const Entry& Get(int i);
int          LastUsed();             // index of the firmware started last, -1 = none
const char*  CardMessage();          // "" = card and folder are fine

// Loads an entry into the SDRAM and checks it. nullptr = OK, otherwise an error text.
const char* Load(int i, Progress progress);
const uint8_t* Image();
uint32_t       ImageSize();

// Keeps the loaded firmware as internal copy ("last used"). Writes only if something changed.
bool Remember(int i, Progress progress);

} // namespace store
