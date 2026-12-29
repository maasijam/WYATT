// WYATT hwtest - memory of the Daisy Seed: SDRAM (64 MB) and QSPI flash (8 MB)
#pragma once

#include "app.h"

namespace app {
namespace memory {

struct Result {
    Run         run;
    int         progress;      // percent, SDRAM
    uint32_t    sdram_errors;  // wrong words
    uint32_t    first_error;   // offset in bytes
    const char* flash_message; // "" = not tested yet
    const char* flash_details; // "" = no wrong bytes
};

void          StartTest();
void          Process();
const Result& TestResult();

} // namespace memory
} // namespace app
