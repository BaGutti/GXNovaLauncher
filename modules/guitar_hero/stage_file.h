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
// from it (@chorus+4.1 is four bars and one beat after it; #2 its second one). The rest of a line after a "#" of its own
// is a comment.
//
// "until" gives the made show back, not an earlier order of the file that was still on: after "10.1 light climax until
// 14.1" and "11.1 light prelude until 12.1" bar 12 has the made light. To have the climax again, order it at 12.1. (Black,
// tint, flash and filter are otherwise: see below.)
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
//     black until ... [fade 0s..5s]           the stage black, the notes and the lyrics over it; it darkens in that time
//     tint red|orange|... [5%..60%] until ... a colour over the stage (30% if not said)
//     flash red|orange|... [0.1s..1s]         a colour at once, gone in that time (0.35s if not said)
//     filter bw|bw_soft|bw_hard|bw_contrast|bw_dark|grey|violet|cyan|ice|sepia until ...
//                                             the whole stage through a filter; needs the game's "song filters" on
//
// Black, tint and flash share one layer, the one the game itself takes away when a song is left, restarted or failed.
// One shows at a time: black over a flash, a flash over a tint, and of two alike the one that started last (two blacks
// that meet are one). When it ends, what is still on under it comes back, 67 ms later: the layer must go before it
// takes another colour, so one that starts sooner than that after another's end waits too. Only the rest of a flash does not. Black, tint and filter must have an "until".
//
// For those whom flashing lights harm, no more than three of black, tint, flash, filter and light (each mood, each "next")
// may come on within a second, as it is seen: a tint that comes back after a flash counts again, and so does a mood after
// an "until". An order that makes it more is refused. A strobe takes three steps a second at most, fewer where other
// orders are close: it gives way to them. NOT counted: "color" orders, fires and spots, the pictures a mood changes on
// the beat, and what is left of the made show, which may have a fast strobe of its own ("replace lights" takes it away).
//
// A black begins to darken at its time and goes at once at its end: "48.5s black until 49.8s fade 0.8s" is wholly black
// from 49.3 s. If no fade is said it takes 0.25 s, or less in a short one (0.25 s or less: none). Over a tint or a
// flash still on it comes at once. A shot given for the moment a black ends is cut to 0.25 s before, unseen, if it is
// wholly black by then.
//
// These three need a game that takes "fadetoblack" as a song's event; an older one plays the rest of the show without them.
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
