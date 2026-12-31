// The show of a song of the player's own (clonehero_import.h): the lights, the cameras, the hands on the necks, the
// drummer, the crowd and the band's way of moving, made from its chart by the rules the game's own songs follow (how
// each number was read from them). The same song gives the same show.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace launcher {

enum class DrumPiece { kKick, kKickLeft, kSnare, kHat, kRide, kCrash, kTom1, kTom2, kFloorTom };

// The show a song brings of its own (rb_performance.h), in milliseconds and in order; what it lacks is made as the others'.
// The members: the guitarist, the bassist, the drummer, the singer.
struct Direction {
  struct Cut {
    enum Size { kAny, kFar, kClose, kNotClose };
    double t = 0;
    uint8_t who = 0;  // a bit a member; none: the stage
    Size size = kAny;
    bool crowd = false, directed = false;  // directed: a shot made for that moment
  };
  std::vector<Cut> cuts;
  // The lights by their names, "(" before them ("(manual_warm"; "(" alone the section's own); "verse" and "chorus" the
  // section's; "next" the next picture.
  std::vector<std::pair<double, std::string>> lights;
  std::array<std::vector<std::pair<double, double>>, 4> spots;
  std::vector<double> pyro;
  enum class State { kIdle, kMellow, kPlay, kIntense, kSolo };
  std::array<std::vector<std::pair<double, State>>, 4> states;
  std::array<std::vector<std::pair<double, int>>, 2> hands;  // the guitarist's and the bassist's left hand: its fret
  std::vector<std::pair<double, uint32_t>> strokes;          // the drummer's, the kit's notes
};

// What the show is made from. Times in milliseconds, each list in order.
struct ShowSong {
  std::string id, genre;
  std::vector<uint32_t> beats;
  struct Bar {
    double t = 0;
    int beats = 4;
  };
  std::vector<Bar> bars;  // each one's start, and one past the last (a staging's times: stage_file.h)
  std::vector<std::pair<double, std::string>> sections;
  std::vector<std::pair<double, double>> sung;  // in any order, over one another or not
  // Their own face animations, from when to when: the guitarist's, the bassist's, the drummer's, the singer's.
  std::array<std::vector<std::pair<double, double>>, 4> faces;
  struct Gem {
    double t = 0;
    uint32_t frets = 0;  // bits 0-4; none: the open note
  };
  std::vector<Gem> guitar, bass;
  std::vector<std::pair<double, DrumPiece>> drums;
  Direction direction;
};

// A script the song runs at a time; its parameters are names, texts or numbers.
struct ShowEvent {
  struct Param {
    std::string key, name;  // `name` when it is one
    float number = 0;
    bool text = false;  // `name` is a text, not a name: what a script puts after another's (fa_type)
    bool whole = false;  // `number` is an integer
    std::vector<uint32_t> integers = {};  // an array of them, when it has any
    // `key` empty: `name` is a flag (fadetoblack's "on"). A `name` of "#" and eight digits is a key as it is.
  };
  uint32_t t = 0;
  std::string script;
  std::vector<Param> params;
};

struct StageShow {
  // The game's note tracks: a time and a word (velocity, note, length) in turn.
  std::vector<uint32_t> lights, hands, drums, crowd;
  struct Cut {
    uint32_t t = 0, length = 0, shot = 0;
  };
  std::vector<Cut> cuts;
  std::vector<ShowEvent> events;  // in order
  // The band's loops, the animations its band_playloop events change between (the game loads the listed ones): the
  // guitarist's, the bassist's, the singer's; a man's and a woman's. Empty: the game's set of one song.
  std::array<std::array<std::vector<std::string>, 2>, 3> loops;
};

StageShow MakeStageShow(const ShowSong& song);

// No more sudden changes of the light than this may start within a second, for those whom flashing harms.
inline constexpr size_t kMostChanges = 3;
inline constexpr uint32_t kStepLength = 40;  // a strobe's picture
// Puts a change at `t` among `seen`, the times of the others in order, unless a second would get more than that with it.
bool AddChange(std::vector<uint32_t>& seen, uint32_t t);
// When a strobe between `from` and `to` takes a step, on eighths of the beat: a third of a second or more apart, and only
// where AddChange lets it. For every strobe that is written here: the made show's, a chart's own, a staging file's.
std::vector<uint32_t> StrobeSteps(uint32_t from, uint32_t to, double beat, std::vector<uint32_t>& seen);

// The choruses (ms) the rest of the band may join in: none in metal.
std::vector<std::pair<double, double>> SingAlongs(const ShowSong& song);

// How hard the song is sung from each of its sections (ms) on, 0 to 1: its genre's, more in the choruses, less in the calm
// parts.
std::vector<std::pair<double, float>> SingingForce(const ShowSong& song);

// The game's own loops for a member of a song of that genre and tempo: the style's, the nearest tempo's, a man's and a
// woman's name each. A singer's with the microphone down where nothing is sung.
enum class LoopKind { kGuitar, kSings, kSilent };
std::vector<std::pair<std::string, std::string>> LoopsFor(LoopKind kind, const std::string& genre, double bpm,
                                                          bool lively = true);
// One of the game's own loops by either of its names: a singer's (with the microphone or without), or a guitar's.
std::optional<std::pair<std::string, std::string>> KnownLoop(const std::string& name, bool singer);
// The guitarist's or the bassist's before it plays: standing with the instrument.
std::pair<std::string, std::string> WaitingLoop(bool bassist);
// Whether a section's name is a chorus', a solo's or a breakdown's.
bool LivelySection(const std::string& name);

}  // namespace launcher
