// WYATT grainstorm - load samples from SD / save recordings to SD
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace app {
namespace sd {

enum class State : uint8_t { NoCard, Idle, Loading, Saving };

static constexpr const char* kDir     = "/samples";
static constexpr size_t      kPathLen = 80;
static constexpr int         kNameLen = 16; // name for saving, without number and extension

bool Init();
void Rescan(); // starts the card again and reads the list, also finds a card that was inserted later
const std::vector<std::string>& Files();

bool StartLoad(int file_idx);
bool StartLoadPath(const char* path);
void DefaultName(char* out, size_t size);                  // next free GS_nnn
bool StartSave(const char* name);                          // to /samples/name.WAV, a used name gets a number: name1, name2 ...
void FileNameFor(const char* name, char* out, size_t size); // file name that StartSave will use, from the file list
const char* SavedName();                                   // file name of the last save
bool        SaveOk();                                      // result of the last save
bool StartSaveUnique(const char* dir, const char* prefix); // next free number
void ClearBuffer();

// File whose content is currently in the buffer ("" = empty or new recording)
const char* SourcePath();
bool        HasAudio();     // something was recorded or loaded
void        ForgetSource(); // a recording starts (audio callback)

// Call from the main loop, works at most budget_ms per call
void Process(uint32_t budget_ms);

State       state();
inline bool Loading() { return state() == State::Loading; }
inline bool Busy() { return state() == State::Loading || state() == State::Saving; }
float       progress();
const char* message();
bool        message_is_error();

} // namespace sd
} // namespace app
