// A song's staging written by hand: a text file that adds to the show made from the chart (stage_show.h), or takes the
// place of parts of it. One order a line:
//
//     show 1                                  the format
//     section 49.8s chorus                    a name for a time, beside the chart's own sections
//     replace cameras lights                  of these kinds only the file's
//     29.1        camera singer close until 31.1
//     @chorus#2   light climax
//     @chorus+4.1 fire front_1 mid_1
//     48.0s       color green until 49.8s
//
// A time is a bar and a beat (29.1: the first beat of bar 29), seconds (48.0s), or a section's start with bars and beats
// from it (@chorus+4.1 is four bars and one beat after it; #2 its second one). "until" gives the made show back. The rest
// of a line after a "#" of its own is a comment.
//
//     camera guitarist|bassist|drummer|singer [close|moving|moving2|solo|back]
//     camera stage [long|mid|venue|back|spotlight|zoom_in|zoom_out], camera crowd, camera shot N
//     zoom in|out [quick|slow] [seconds]
//     light prelude|exposition|rising|tension|climax|falling|resolution|silhouette|wash|intro|blackout|flare|strobe|next
//     color red|orange|yellow|green|blue|purple|magenta|white|off
//     spot guitarist|bassist|drummer|singer on|off, spot color red|...
//     fire front_1..4|mid_1..4|back_1..4|top_1..4|generic|special ...
//     crowd cheer|whistle|surge|swell|long|end
//     loop guitarist|bassist|singer calm|lively|wait|a loop's name
//
// Up to 4000 orders (each fire is one) in a file of up to 1 MB; the log has the first fifty remarks.
//
// The kinds of "replace": cameras, zooms, lights, colors, spots, fires, crowd, loops.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "stage_show.h"

namespace launcher {

// The file's orders put into `show`, which MakeStageShow made from `song`. What a line says that cannot be done is left
// out and said in the result ("line 12: ..."), as is what will probably not look right; the other lines count.
std::vector<std::string> ApplyStaging(std::string_view text, const ShowSong& song, StageShow& show);

}  // namespace launcher
