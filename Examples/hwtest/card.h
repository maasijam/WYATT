// WYATT hwtest - SD card
#pragma once

#include "app.h"

namespace app {
namespace card {

enum Step { WRITE, READ, READ_FAST, STEPS };
enum Outcome : uint8_t { NOT_RUN, PASSED, ERROR };

struct Result {
    Run      run;
    int      step;      // running
    Outcome  outcome[STEPS];
    float    speed[STEPS]; // MB/s
    char     error[40]; // "" = none
};

struct Info {
    bool        found;    // card with a file system that can be read
    float       gigabyte;
    const char* format;
};

bool Mount(); // starts the card from scratch, also one that was inserted later
void StartTest();
void Process();

const Info&   CardInfo();
const Result& TestResult();
int           Progress(); // percent of the current step

bool        SaveReport(); // writes the list of all results to HWTEST.TXT
const char* ReportMessage();

} // namespace card
} // namespace app
