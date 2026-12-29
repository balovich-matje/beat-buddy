#pragma once
#include "audio.h"

// Live onsets can revise the estimated beat in either direction. Follow
// those corrections gradually, without replaying a step or skipping ahead.
struct ShuffleClock {
  double last = -1, phase = 0, rate = 1.65, previous = 0;
  Motion motion = Motion::Rest;
  Beat advance(Beat music, double now) {
    const double beat = music.songBeat;
    const int halfBeat = int(phase * 2);
    double dt = now - last;
    if (last < 0 || dt > .3 || beat < previous - 2) {
      // Do not flash the tail of the previous drawing on startup.
      // The audio clock may land a fraction below a subdivision.
      const double next = std::min(std::ceil(beat*2)/2, std::ceil(beat*3)/3);
      phase = next - beat < .045 ? next : beat;
      motion = music.motion;
      rate = music.bpm > 0 ? music.bpm / 60. : 1.65;
    } else if (dt > 0 && music.bpm > 0) {
      // Track the detected pulse even above 129 BPM. Limit corrections,
      // not the underlying tempo, and never replay whole missed strides.
      rate = music.bpm / 60.;
      const double error = std::remainder(beat - phase - rate * dt, 1.);
      const double limit = .14 * rate;
      phase += dt * (rate + std::clamp(4 * error, -limit, limit));
    } else if (dt > 0) {
      double speed = qBound(0., (beat - previous) / dt, 3.);
      rate += (speed - rate) * (1 - std::exp(-dt * 2));
      double correction = 2 * (beat - phase - rate * dt);
      phase += dt * qBound(.9, rate + correction, 2.15);
    }
    previous = beat;
    last = now;
    // A short dip in the signal must not swap in a rest pose mid-step.
    if (int(phase * 2) != halfBeat)
      motion = music.motion;
    music.motion = motion;
    music.songBeat = phase;
    return music;
  }
};

// Finish the current pair of quarter-beat drawings before switching
// intensity. The underlying beat and its timing remain untouched.
struct JumpIntensity {
  int half = -1;
  bool soft = false, accent = false, brisk = false;
  bool fastTrack = false;
  int turns = 0, lastSpin = -6, spins = 0, strongHalves = 0;
  Motion motion = Motion::Rest;
  bool drop = false;
  Beat advance(Beat input) {
    const int slot = int(input.songBeat * 2);
    // Pick a finish at bar entry. Never interrupt a turn on an energy dip.
    const int bar = slot / 8;
    if (half < 0 || bar != half / 8) {
      if (half < 0 || slot < half) {
        lastSpin = bar - 3;
        spins = strongHalves = 0;
      }
      turns = 0;
      fastTrack = input.bpm > 160;
      if (slot % 8 == 0 && bar - lastSpin >= (input.drop ? 5 : 8) &&
          (input.drop || input.motion == Motion::Dance)) {
        const bool sustained = strongHalves >= 12 && input.bpm >= 110;
        turns = (input.drop || sustained) && spins % 3 == 1 && input.bpm <= 160 ? 2 : 1;
        ++spins;
        lastSpin = bar;
      }
    }
    // Jumpstyle 2 chooses the whole step on contact, even on a brief dip.
    if (half < 0 || half / 2 != slot / 2) {
      brisk = input.bpm >= 120;
      soft = input.motion == Motion::Rest && !input.drop;
      accent = input.motion == Motion::Dance || input.drop;
    }
    if (slot != half) {
      strongHalves = input.drop || input.motion == Motion::Dance
                         ? std::min(12, strongHalves + 1) : 0;
      half = slot;
      motion = input.motion;
      drop = input.drop;
    }
    input.motion = motion;
    input.drop = drop;
    return input;
  }
};

struct Step {
  int frame;
  bool reverse;
  double slide, lift; // Fractions of the overlay height.
};

// Optional upper-body routines share the continuous song clock.
inline Step armDance(const Beat &music, int dance,
                     bool industrialFootwork = false) {
  const double b = music.songBeat;
  const int beat = int(b);
  const double phase = b - beat;
  const bool quiet = music.motion == Motion::Rest && !music.drop;
  const double bounce = std::sin(phase * 3.14159265);
  if (dance == 4) {
    // Each side owns four drawings: contact, hair follow-through, dip, release.
    int side = beat % 2;
    int key = 0;
    if (phase >= .78)
      key = 3;
    else if (!quiet && phase < .28 && music.bpm >= 120)
      key = 1;
    else if (!quiet && phase >= .42 && (music.drop || beat % 4 >= 2))
      key = 2;
    return {95 + side * 4 + key, false,
            (quiet ? .009 : .023) * std::cos(b * 3.14159265),
            (quiet ? .005 : .016) * bounce};
  }
  if (dance == 6) {
    if (industrialFootwork) {
      // Each four-beat phrase starts on a stable footing. Pivot within
      // the drawings so the supporting boot stays on the floor.
      static constexpr int phrases[][8] = {
          {4, 16, 17, 19, 5, 4, 18, 16},     // jab, reset, lunge
          {1, 23, 20, 21, 22, 23, 2, 1},     // low scoop and sweep
          {12, 24, 25, 14, 26, 27, 15, 0},   // overhead, snap, recover
          {3, 28, 29, 30, 31, 3, 8, 1},      // step through a turn
          {4, 19, 5, 16, 17, 23, 22, 1},
          {8, 20, 21, 3, 9, 10, 11, 31},
          {12, 13, 25, 6, 7, 27, 20, 23},
          {1, 28, 29, 30, 31, 21, 20, 0}};
      static constexpr int easy[] = {0, 1, 23, 1, 4, 16, 4, 0};
      int key = quiet ? easy[beat % 8] : phrases[(beat / 4) % 8][int(b * 2) % 8];
      return {111 + key, bool((beat / 4) % 2), 0., 0.};
    }
    // Industrial: alternate planted sweeps and punches with a full turn
    // and an overhead wind-up. Land heavy accents on whole beats.
    static constexpr int industrial[][8] = {
        {0, 1, 2, 4, 5, 4, 7, 1},      {3, 0, 8, 4, 5, 6, 7, 0},
        {12, 13, 3, 8, 9, 10, 11, 12}, {13, 14, 15, 0, 3, 1, 2, 4},
        {5, 4, 9, 6, 7, 8, 3, 1},      {2, 1, 12, 13, 15, 0, 7, 4},
        {5, 8, 9, 10, 11, 14, 15, 0},  {3, 12, 13, 14, 15, 8, 2, 1}};
    static constexpr int guard[] = {0, 4, 1, 0, 8, 1, 4, 0};
    int key =
        quiet ? guard[beat % 8] : industrial[(beat / 4) % 8][int(b * 2) % 8];
    bool reverse = (beat / 4) % 2;
    // The boots share a pivot across all sixteen drawings. Let the
    // shoulders and torso carry the accents without sliding the feet.
    return {111 + key, reverse, 0., 0.};
  }
  // Use the angular lock (6) only twice per 32 beats.
  // Alternate wrist rolls, overhead arcs and punches, then mirror the sequence.
  static constexpr int electro[][8] = {
      {0, 1, 2, 4, 5, 7, 3, 6}, {1, 0, 2, 3, 7, 5, 4, 3},
      {5, 4, 1, 0, 2, 3, 4, 7}, {1, 7, 4, 5, 4, 3, 2, 0},
      {1, 2, 0, 4, 7, 5, 4, 6}, {3, 1, 2, 0, 1, 4, 7, 5},
      {0, 2, 4, 3, 1, 7, 5, 4}, {5, 7, 3, 1, 2, 4, 1, 3}};
  static constexpr int rest[] = {0, 1, 7, 4};
  const int slot = int(b * 2) % 8;
  const int key = quiet ? rest[beat % 4] : electro[(beat / 4) % 8][slot];
  const bool reverse = ((beat / 4) + (beat / 32)) % 2;
  // The outstretched poses are off-centre. Recenter the hips so an
  // outward arm strike doesn't pull the standing foot across the floor.
  static constexpr double balance[] = {-.03, -.010, -.023, -.009,
                                       .004, .03, -.004, .026};
  return {103 + key, reverse, (reverse ? -1 : 1) * balance[key] +
          (quiet ? .005 : .019) * std::sin(b * 1.57079633),
          (quiet ? .005 : music.drop ? .028 : .016) * bounce};
}

// Half-beat keys. Every phrase enters and leaves through a front-facing
// stance. Each profile block has a diagonal transition on either side.
namespace Glide {
enum class Facing { Front, Diagonal, Profile };
inline Facing facing(int pose) {
  if (pose >= 211 && pose <= 214)
    return Facing::Diagonal;
  if ((pose >= 207 && pose <= 218) || (pose >= 31 && pose <= 34) ||
      (pose >= 79 && pose <= 82) || (pose >= 87 && pose <= 90))
    return Facing::Profile;
  return Facing::Front;
}

inline Step shuffle(const Beat &music) {
  const double beat = std::max(0., music.songBeat);
  const int phrase = int(beat / 8);
  const double local = beat - phrase * 8;
  const int slot = int(local * 2);

  const bool quiet = music.motion == Motion::Rest && !music.drop;
  const bool glide = phrase % 4 == 0 || phrase % 4 == 3;
  // Face left while gliding right. A forward shuffle travels the other
  // way. Mirror the entire phrase, never just an isolated profile key.
  const double direction = phrase % 2 ? -1. : 1.;
  const bool reverse = glide ? direction < 0 : direction > 0;
  constexpr int entry[][4] = {{36, 85, 212, 215},
                              {37, 84, 213, 80},
                              {38, 92, 214, 88},
                              {37, 93, 211, 215}};
  constexpr int exit[][4] = {{213, 85, 84, 37},
                             {212, 86, 93, 38},
                             {211, 94, 85, 36},
                             {214, 92, 91, 35}};
  const int row = phrase % 4;
  // Two weight transfers. Toe offsets are relative to the centered
  // head in the 512 px art. Move the body back as the toe comes forward.
  constexpr int steps[][8] = {{207, 208, 209, 210, 217, 218, 216, 210},
                              {79, 80, 81, 34, 32, 33, 34, 80},
                              {89, 90, 79, 80, 81, 88, 89, 80},
                              {217, 218, 216, 210, 207, 208, 209, 210}};
  constexpr int soft[] = {215, 216, 218, 215};
  int pose = slot < 4          ? entry[row][slot]
                   : slot >= 12      ? exit[row][slot - 12]
                   : quiet && !glide ? soft[slot % 4]
                                     : steps[row][slot - 4];
  auto ease = [](double x) { return x * x * (3 - 2 * x); };
  // Adjacent phrases share the same endpoint. Only reverse at rest,
  // so neither a turn nor a change in intensity snaps back to center.
  // Two strides must span twice the 94 px toe travel at 90% scale.
  constexpr double reach = 94 * .9 / 512;
  double slide = reach * (2 * ease(local / 8) - 1);
  if (glide) {
    // Use the intermediate sole views on both legs. Neither weight
    // transfer now skips from a central toe straight to full extension.
    constexpr int contacts[] = {207, 208, 209, 218, 216, 210,
                                217, 208, 209, 218, 216, 210};
    constexpr double toes[] = {48, 28, 9, -9, -25, -46, 42, 28, 9, -9, -25, -46};
    const double position = (local - 2) * 3;
    const int start = row == 3 ? 6 : 0;
    if (position >= 0 && position < 12)
      pose = contacts[(int(position) + start) % 12];
    auto planted = [&](int key) {
      if (key < 0 || key >= 12)
        return key < 0 ? -reach : reach;
      const double anchor = key < 6 ? -reach / 2 : reach / 2;
      const double toe = toes[(key + start) % 12];
      return anchor + std::clamp(-toe * .9 / 512, -reach / 2, reach / 2);
    };
    // Carry the pelvis through each exchange. Keep most travel close to
    // the pose switch, with a short plateau while the toe bears weight.
    const int next = int(std::round(position));
    const double blend = ease(std::clamp((position - next) * 3.4 + .5, 0., 1.));
    slide = (1 - blend) * planted(next - 1) + blend * planted(next);
  }
  const double lift = glide ? 0.
                            : (quiet        ? .004
                               : music.drop ? .03
                                            : .016) *
                                  std::abs(std::sin(local * 3.14159265));
  return {pose, reverse, direction * slide, lift};
}
} // namespace Glide

// Each bar enters and exits through the front or a quarter turn. Negative
// entries change the leading side inside a phrase, through front or back.
inline Step jumpTricks(const Beat &music, const JumpIntensity &jump) {
  const double beat = std::max(0., music.songBeat);
  const int bar = int(beat / 4), count = int(beat) % 4;
  const double phase = beat - int(beat);
  const int lead = bar % 20 == 8 ? bar - 1 : bar;
  const bool mirror = ((lead + lead / 5 + lead / 20) % 2) != 0;
  const double pulse = std::sin(phase * 3.141592653589793);
  static constexpr int phrases[][12] = {
      {267,268,269, 271,270,271, 272,273,-272, -268,-269,-267}, // leg key, side snap
      {275,276,277, 278,275,282, 279,280,281, 282,298,272}, // wheel grab and release
      {71,243,245, 247,249,251, 253,255,258, 261,264,275}, // hard four
      {274,238,236, 223,241,271, 267,-298,-296, -295,-296,272}, // cross to pointe
      {275,229,284, 285,286,289, 290,-284,-283, -229,-275,267}, // back wheel, switch
      {296,295,296, 298,279,297, 282,296,267, -296,-295,-267}, // slide and punch
      {268,279,280, 282,239,279, 298,272,-268, -271,-270,-269}, // knee grab, kick out
      {71,244,246, 248,250,252, 254,256,257, 259,262,265}, // six-step lead
      {266,245,248, 249,252,253, 255,258,275, 276,278,267}, // finish and catch
      {274,68,65, 67,235,238, 223,236,267, 273,272,274}, // old school
      {275,219,220, 219,59,60, 61,259,262, 264,275,267}, // heel grab to curl
      {267,296,298, 279,292,294, 295,296,282, 297,268,272}, // tuck and land
      {228,229,283, 286,290,288, 289,287,284, 229,228,227}, // back kick and unwind
      {271,269,268, 267,-296,-298, -282,-280,-279, -297,-298,272}, // inside lock
      {71,59,40, 249,39,59, 60,61,62, 168,170,268}, // in/out kicks
      {274,268,271, 222,241,223, 68,-271,-269, -268,-272,-273}, // double side
      {228,275,276, 277,278,282, 279,293,294, 298,267,272}, // grab to flying kick
      {267,296,295, 298,240,282, 279,280,297, 298,272,273}, // toe dig and pull
      {271,279,282, 275,291,294, 296,267,-298, -279,-282,-272}, // scissors
      {168,169,170, 171,221,224, 223,238,236, 68,65,67}}; // diagonal wheel
  const int slot = bar % 20;
  // Keep both halves of the six-step together. Rotate the other combinations
  // through different musical positions on subsequent passes.
  const int id = slot % 10 == 7 || slot % 10 == 8 ? slot :
      (slot + (bar / 20 % 2 ? 10 : 0)) % 20;
  const bool spin = jump.turns && slot != 7 && slot != 8;
  if (spin) {
    const double t = count + phase;
    const int laps = jump.turns;
    const double duration = laps == 2 ? 2.25 : jump.fastTrack ? 1.6 : 1.25;
    if (t >= 1 && t < 1 + duration)
      return {227 + int((t - 1) * 8 * laps / duration) % 8, mirror, 0.,
              .017 * std::sin((t - 1) * 3.14159265 / duration)};
    if (t >= 1) {
      // Resolve the final eighth-turn at the same cadence as the spin,
      // then drive the free knee through to the next whole-beat contact.
      const double elapsed = t - 1 - duration;
      const double contact = duration / (8 * laps);
      if (elapsed < contact)
        return {227, mirror, 0., 0.};
      const double side = mirror ? -1. : 1.;
      if (count == (laps == 2 ? 3 : 2)) {
        const double u = (elapsed - contact) / (std::ceil(duration) - duration - contact);
        const double bounce = std::sin(u * 3.14159265);
        // At high tempo there is only a fifth of a beat left for the knee.
        return {!jump.fastTrack && u < .5 ? 268 : 269, mirror, .015 * side * u,
                .018 * bounce * bounce};
      }
      // A single turn leaves one complete beat for a short snap and recoil.
      const bool snap = !jump.soft && phase >= .36 && phase < .53;
      const int pose = phase < .36 ? 271 : snap ? 270 : phase < .72 ? 269 : 272;
      const double shift = pose == 272 ? -.021 : snap ? .036 : .015;
      return {pose, mirror, side * shift, (jump.soft ? .004 : .02) * pulse * pulse};
    }
    return {phase < .35 ? 267 : phase < .72 ? 268 : 238, mirror,
            phase < .72 ? 0. : (mirror ? -.028 : .028), .01*pulse};
  }
  const int *row = phrases[id] + 3 * count;
  int key = phase < .36 ? 0 : phase < .68 ? 1 : 2;
  if (jump.soft || (!jump.brisk && !jump.accent && count % 2 == 0))
    key = phase < .55 ? 0 : 2;
  // Keep the middle view of a pivot even when resting.
  if (((id == 4 || id == 12) && (count == 0 || count == 3)) ||
      (id == 10 && count == 3) || (id == 18 && count == 2))
    key = phase < .36 ? 0 : phase < .68 ? 1 : 2;
  int pose = std::abs(row[key]);
  const bool reverse = mirror != (row[key] < 0);
  if (jump.soft) {
    if (pose == 291 || pose == 292 || pose == 293) pose = 282;
    if (pose == 297 || pose == 239 || pose == 281) pose = 279;
    if (pose == 222 || pose == 235 || pose == 241) pose = 271;
    if (pose == 277) pose = 275;
  }
  // Retract extended kicks early. Keep the approach and landing legible.
  if (key == 1 && phase >= .57 &&
      (pose == 270 || pose == 241 || pose == 239 || pose == 39 || pose == 293))
    pose = std::abs(row[2]);
  if (jump.brisk && !jump.soft && phase >= .19 && phase < .36) {
    if (pose == 275 && row[1] == 276) pose = 282;
    else if (pose == 259 && row[1] == 262) pose = 261;
    else if (pose == 247) pose = 248;
    else if (pose == 268 && row[1] == 279) pose = 298;
    else if (pose == 267 && row[1] == 268) pose = 272;
    else if (pose == 279 && row[1] == 280) pose = 282;
    else if (pose == 271 && row[1] == 270) pose = 269;
    else if (pose == 243) pose = 244;
    else if (pose == 249) pose = 250;
    else if (pose == 275 && row[1] == 219) pose = 246;
    else if (pose == 279 && row[1] == 293) pose = 292;
  }
  // Crouched airborne drawings already shorten the silhouette by
  // 20-25 atlas pixels. Split registration between crown and hips.
  // A full head-height offset makes the hips pop down on landing.
  const double tuck = pose == 292 ? .073 : pose == 293 ? .071 : pose == 291 ? .02 : 0.;
  const bool flight = !jump.soft && row[1] >= 291 && row[1] <= 293;
  const double lift = (jump.soft ? .004 : jump.accent ? .027 : .013) * pulse * pulse;
  // Center the weight over the planted leg. Apply registration in each
  // drawing's local facing, including lead changes within a single bar.
  double shift = 0.;
  switch (pose) {
    case 219: case 220: shift = -.036; break;
    case 39: shift = .054; break;
    case 238: shift = .042; break;
    case 221: case 241: shift = .023; break;
    case 224: shift = .036; break;
    case 272: case 288: case 276: case 235: shift = -.021; break;
    case 171: shift = -.010; break;
    case 59: shift = -.021; break;
    case 271: case 269: shift = .015; break;
    case 270: case 281: shift = .036; break;
    case 283: case 291: shift = .021; break;
  }
  if (reverse != mirror) shift = -shift;
  if (id == 5 || id == 17)
    shift += .025 * std::sin((count + key / 3.) * 1.57079633);
  return {pose, reverse, mirror ? -shift : shift, tuck + lift + (flight ? .045 * pulse * pulse : 0.)};
}

// A foot lands on each count. Keep the contact readable, then recoil and
// prepare the next step. The profile drawings also bridge into diagonal poses.
inline Step jumpSecond(const Beat &music, const JumpIntensity &jump) {
  const double b = std::max(0., music.songBeat);
  const int beat = int(b), bar = beat / 4, count = beat % 4;
  const double phase = b - beat;
  const bool quiet = jump.soft;
  const bool strong = jump.accent;
  const double pulse = std::sin(phase * 3.141592653589793);
  const double lift = (quiet ? .005 : strong ? .027 : .014) * pulse * pulse;

  // Enter and leave the spin through the left profile. A complete rotation
  // is the only time the back faces the viewer.
  if (jump.turns && count >= 1) {
    const double turn = count - 1 + phase;
    const double duration = jump.fastTrack ? 1.6 : 1.25;
    if (turn < duration)
      return {227 + (2 + int(8 * turn / duration)) % 8, false, 0.,
              .016 * std::sin(turn / duration * 3.141592653589793)};
    if (count == 2)
      return {phase < .79 ? 229 : 59, false, 0., 0.};
    return {phase < .36 ? 243 : phase < .72 ? 246 : 247, false, 0., lift};
  }

  struct Count {
    int land, rebound, prepare;
    int snap = 0; // brief extension, only on a strong pulse
  };
  static constexpr Count steps[][4] = {
      // Four-step, changing support through two compact passes.
      {{243,245,247}, {249,251,253}, {255,256,258}, {261,263,265}},
      // Six-step over the bar line, followed by two linking steps.
      {{244,246,248}, {250,252,254}, {256,257,259}, {260,262,264}},
      {{266,245,248}, {249,252,253}, {254,255,257}, {258,260,264}},
      // In/out kicks and a heel tuck.
      {{243,246,248}, {249,40,59,39}, {60,61,59}, {256,258,265}},
      // Wheel grab, release through a bent knee, side kick.
      {{243,245,59}, {219,236,223,220}, {238,223,70,241}, {68,65,59}},
      // Cross-step and knee key, then return to profile.
      {{59,65,68}, {67,236,238}, {223,70,68,240}, {65,59,265}},
      // Reverse heel sweep and low forward tap.
      {{264,262,260}, {259,257,255}, {256,254,252}, {251,249,247}},
      // Fold and release, alternating the diagonal and side views.
      {{243,246,59}, {219,60,61}, {59,40,252,73}, {256,258,265}}};
  static constexpr int order[] = {0,3,1,2,4,5,0,6,7,0,4,3,6,1,2,5};
  const int phrase = order[bar % 16];
  const auto &row = steps[quiet ? (bar % 2 ? 6 : 0) : phrase][count];
  int frame = row.land;
  if (quiet || (!jump.brisk && !strong && count % 2 == 0)) {
    if (phase >= .55) frame = row.prepare;
  } else if (strong && row.snap && phase < std::min(.22, music.bpm * .085 / 60.)) {
    frame = row.snap;
  } else if (jump.brisk && row.land == 243 && phase >= .25 && phase < .50) {
    frame = 244; // one extra drawing to start the heel curl
  } else if (phase >= .75) {
    frame = row.prepare;
  } else if (phase >= .37) {
    frame = row.rebound;
  }
  // Counter the asymmetric silhouette of a tucked or outstretched leg.
  const double balance = frame == 219 ? -.036 : frame == 39 ? .045 :
                         frame == 238 || frame == 241 ? .023 : 0.;
  return {frame, false, balance, lift};
}

// Four-beat combinations start and finish facing the audience. Only
// a committed spin can show the back. Preserve the axis through both laps.
inline Step jumpCombo(const Beat &music, int turns, bool fastTrack = false) {
  const double b = std::max(0., music.songBeat);
  const int bar = int(b / 4);
  const double local = b - 4 * bar;
  const int key = int(local * 2);
  const bool reverse = ((bar / 2 + bar / 7) % 2) != 0;
  const bool quiet = music.motion == Motion::Rest && !music.drop;
  const bool strong = music.motion == Motion::Dance || music.drop;
  if (turns) {
    // Lock the spin duration at bar entry. Allow an extra half beat
    // above 160 BPM so a 30 Hz display can resolve all eight views.
    const double duration = fastTrack ? 1.5 : double(turns);
    if (local < 1)
      return {key ? 223 : 238, reverse, 0., 0.};
    if (local < 1 + duration) {
      const double progress = (local - 1) / duration;
      return {227 + int(progress * turns * 8) % 8, reverse, 0.,
              .009 * std::sin(progress * 3.14159265)};
    }
    constexpr int landing[] = {227, 238, 68, 223};
    const int index = key == 7 ? 3 : key - int(2 * (1 + duration));
    return {landing[index], reverse, 0., 0.};
  }
  // Bent knees and heel curls carry the rhythm. Each optional accent
  // briefly replaces the start of its recovery, never the whole half beat.
  struct Phrase {
    int steps[8];
    int slot, peak;
  };
  constexpr Phrase combos[] = {
      {{67, 223, 236, 66, 238, 221, 68, 65}, 4, 241},
      {{238, 170, 59, 219, 60, 40, 71, 68}, 4, 220},
      {{65, 68, 67, 237, 70, 223, 238, 68}, -1, 0},
      {{67, 170, 169, 221, 224, 168, 171, 223}, 2, 239},
      {{223, 236, 70, 64, 68, 67, 70, 66}, 4, 242},
      {{238, 71, 40, 74, 60, 61, 62, 68}, 2, 73},
      {{238, 221, 224, 169, 170, 168, 221, 223}, -1, 0},
      {{66, 71, 40, 59, 72, 71, 65, 67}, 2, 39},
      {{223, 238, 221, 224, 169, 170, 236, 223}, 2, 222},
      {{67, 171, 42, 219, 60, 74, 71, 70}, -1, 0}};
  constexpr int order[] = {0, 5, 3, 1, 4, 6, 2, 8, 9, 0, 7, 4, 3, 2, 1, 6};
  const auto &row = combos[order[(bar + 5 * (bar / 16)) % 16]];
  int pose = row.steps[key];
  const double phase = local - key * .5;
  const double peak = qBound(.12, music.bpm * .09 / 60., .24);
  if (strong && key == row.slot && phase < peak)
    pose = row.peak;
  if (!strong && (pose == 237 || pose == 236))
    pose = 65;
  if (quiet) {
    if (pose == 219) pose = 40;
    if (pose == 224) pose = 170;
  }
  double lift = (quiet ? .004 : strong ? .034 : .014) * std::sin((b - int(b)) * 3.14159265);
  if (pose == 236 || (strong && row.peak == 242 && key == row.slot))
    lift += .065 * std::sin((local * 2 - key) * 3.14159265);
  if (pose == 237) lift = 0;
  return {pose, reverse, 0., lift};
}

// One wheel per 32 beats. Hold the accent and use the offbeat for
// recovery. Quiet substitutions preserve facing across energy changes.
inline Step jumpWheels(const Beat &music) {
  // Four beats per row, ordered as contact / recovery pairs.
  static constexpr int keys[][8] = {
      {67, 68, 223, 66, 222, 221, 224, 170}, // cross, side kick, knee grab
      {41, 59, 219, 220, 219, 42, 74, 62}, // heel hook and rear extension
      {169, 170, 65, 64, 70, 69, 167, 171},
      {73, 219, 225, 75, 76, 77, 226, 165}, // turn through the rear grab
      {159, 162, 75, 225, 220, 219, 61, 60},
      {39, 40, 72, 170, 224, 221, 222, 223},
      {66, 68, 63, 71, 73, 74, 41, 62},
      {221, 222, 223, 67, 70, 69, 65, 68}};
  const double b = std::max(0., music.songBeat);
  const int beat = int(b), slot = beat % 32;
  const double phase = b - beat;
  const bool quiet = music.motion == Motion::Rest && !music.drop;
  const bool strong = music.motion == Motion::Dance || music.drop;
  const bool reverse = ((beat / 32) % 2 != 0) != (slot >= 16);
  int pose = keys[slot / 4][slot % 4 * 2 + int(phase * 2)];
  // Alternate rear footwork on the mirrored pass.
  if (beat / 32 % 2 && slot >= 13 && slot <= 17) {
    constexpr int sweep[] = {225, 172, 163, 164, 166, 160, 161, 159, 174, 225};
    pose = sweep[(slot - 13) * 2 + int(phase * 2)];
    if (pose == 174)
      return {174, !reverse, 0., (quiet ? .005 : .015) * std::sin(phase * 3.14159265)};
  }
  if (quiet) {
    // Let a few planted beats breathe during breakdowns.
    if (slot == 0 || slot == 9 || slot == 24 || slot == 31)
      pose = keys[slot / 4][slot % 4 * 2];
    switch (pose) {
    case 219: pose = 59; break;
    case 220: pose = 41; break;
    case 222: pose = 67; break;
    case 224: pose = 71; break;
    case 225: pose = 172; break;
    case 226: pose = 76; break;
    }
  }
  // Short pickup before a landing. Leave the kicks visible for half a beat.
  if (strong && phase >= .75 && music.bpm < 165) {
    if (slot == 8) pose = 168;
    if (slot == 14) pose = 78;
    if (slot == 16) pose = 173;
    if (slot == 24) pose = 64;
  }
  double lift = quiet ? .005 : strong ? .036 : .015;
  if (strong && (slot == 6 || slot == 14 || slot == 20 || slot == 25))
    lift += .025;
  return {pose, reverse, 0., lift * std::sin(phase * 3.14159265)};
}

// Groove stays planted. Connect the folded arms, hip and shoulder poses
// through their matching neutral stance, changing lead every 32 beats.
inline Step plantedGroove(const Beat &music) {
  const double b = std::max(0., music.songBeat);
  const int beat = int(b);
  if (!music.drop && music.motion == Motion::Rest) {
    constexpr int sway[] = {47,184,185,186,47,188,189,190};
    return {sway[beat % 8], false, 0., 0.};
  }
  constexpr int phrases[][8] = {
    {47,48,49,51,49,48,49,50},           // pop into folded arms
    {175,176,177,178,179,180,181,182},   // shoulder roll
    {50,51,52,51,49,51,48,47},
    {183,184,185,186,187,188,189,190},   // side-to-side transfer
    {47,48,49,51,196,195,196,191},
    {191,192,193,194,198,194,193,191},
    {51,52,53,54,197,54,196,51},
    {49,48,49,50,51,49,48,47}
  };
  constexpr int accent[] = {51,52,53,197,53,54,196,51};
  // A sustained mid-energy section still gets the shoulder and chest
  // phrases. Reserve overhead hits for full energy.
  const bool soft = !music.drop && music.motion == Motion::Sway;
  const int bar = (beat / 4) % (soft ? 4 : 8);
  const auto &row = music.drop && (bar == 2 || bar == 6) ? accent : phrases[bar];
  const double lift = (music.drop ? .016 : soft ? .005 : .009) * std::sin((b-beat)*3.14159265);
  return {row[int(2*b) % 8], (beat / 32) % 2 != 0, 0., lift};
}

// Sheet rows: running man, heel/toe, jumpstyle, turn. Negative cues mirror
// a pose using -(index + 1), so even pose zero can face either way.
inline Step footwork(const Beat &music, int dance, bool extended,
                     bool shuffleSteps = false, bool turns = false,
                     bool allowSpin = true) {
  const double b = music.songBeat;
  const int beat = int(b);
  const double phase = b - beat;
  const int tick = int(b * 4);
  const bool quiet = music.motion == Motion::Rest && !music.drop;
  const bool strong = music.motion == Motion::Dance || music.drop;
  const double pulse = std::sin(phase * 3.14159265);
  // Travel reverses every four beats. Keep its position
  // continuous even when energy or the current step changes.
  double slide =
      (dance == 0 || dance == 1) ? -.125 * std::sin(b * .7853981634) : 0;
  double lift = 0;
  int cue;
  static constexpr int taps[] = {5, 4, -6, 4};
  static constexpr int cross[] = {7, 5, 4, 6, -8, -6, 4, -7};
  static constexpr int run[] = {0, 1, 2, 3, 0, 1, 9, 3};
  static constexpr int turn[] = {12, 13, 14, 24, 25, 26, -28, -14};
  static constexpr int kicks[] = {8,  10, 9, 28, 29, 30, 31, 2,
                                  10, 0,  3, 28, 11, 30, 31, 9};
  static constexpr int pop[] = {19, 20, 21,  22, 23, 20, -22, 19,
                                17, 16, -18, 20, 18, 19, -19, 16};
  static constexpr int groove[] = {17, 16, 18,  19, -19, 19, 17, 20,
                                   21, 20, -22, 20, 22,  23, 19, 16};
  // Quarter-beat keys. Each group starts with a contact or accent,
  // then recovers, transfers weight and prepares the next contact.
  static constexpr int jump[][16] = {
      {8, 10, 9, 28, 29, 30, 31, 2, 10, 42, 3, 28, 11, 30, 31,
       33}, // front/back
      {36, 34, 35, 38, 32, 33, 34, 35, -37, -35, -36, -39, -33, -34, -36,
       39}, // crosses
      {42, 43, 41, 40, 29, 30, 40, 43, 10, 42, 41, 40, 11, 28, 31,
       45}, // scissors
      {44, 45, 46, 25, -45, -46, -47, 26, -30, -31, -32, -10, -9, -11, -10,
       39}, // pivot
      {-37, -38, -35, -36, 36, 37, 34, 35, 32, 38, 39, 47, -33, -39, 39, -29},
      {-12, -31, -32, -10, -9, -11, -4, -29, -30, -31, -41, -44, -43, -42, -41,
       -46},
      {-45, -46, -47, 15, 44, 45, 24, 27, 8, 9, 31, 28, 29, 30, 31, 38},
      {32, 33, 34, 35, -33, -34, 39, 47, 36, 37, 35, 33, 10, 3, 31, 9}};
  static constexpr int build[] = {42,  43,  40,  31,  10,  3,   11,  28,
                                  36,  34,  -37, -35, 37,  35,  -38, 39,
                                  -43, -44, -41, -32, -11, -4,  -12, -29,
                                  -37, -35, 36,  34,  -38, -36, 37,  31};
  const bool freestyleKick = dance == 0 && (beat / 4) % 4 == 2;
  if (turns && dance == 2) {
    // All intensities share the same route. Each row spans one beat.
    // Landmarks in columns zero and two also form the slower routine.
    // Change mirror only while facing away or passing through the front.
    static constexpr int route[32][4] = {
        {39, 60, 40, 41}, {60, 61, 59, 42}, {167, 171, 168, 170}, {64, 65, 66, 68},
        {67, 68, 69, 70}, {63, 71, 73, 74}, {42, 40, 41, 62}, {169, 168, 170, 171},
        {73, 74, 75, 172}, {77, 76, 160, 159}, {163, 164, 165, 166}, {162, 161, 76, 77},
        {172, 75, 74, 61}, {59, 42, 62, 71}, {65, 64, 68, 66}, {67, 68, 69, 70},
        {171, 170, 169, 168}, {74, 73, 72, 71}, {65, 66, 71, 62}, {41, 40, 59, 42},
        {74, 73, 75, 172}, {160, 159, 161, 162}, {76, 77, 78, 173},
        {-175, 172, 42, 62}, // mirrored 174 looks over the exit shoulder
        {71, 64, 67, 68}, {69, 70, 171, 62}, {41, 40, 60, 42}, {73, 74, 72, 71},
        {171, 170, 169, 168}, {65, 64, 66, 67}, {68, 69, 70, 71}, {171, 168, 62, 71}};
    int slot = beat % 32;
    bool reverse = (beat / 32) % 2;
    if ((slot >= 12 && slot < 21) || slot >= 23)
      reverse = !reverse;
    const bool pivot = slot == 8 || slot == 12 || slot == 13 || slot == 17 ||
                       slot == 18 || slot == 20 || slot == 23 || slot == 25;
    const int key = quiet && !pivot ? 0 : strong ? tick % 4 : tick % 4 / 2 * 2;
    int pose = route[slot][key];
    if (pose < 0) {
      pose = -pose - 1;
      reverse = !reverse;
    }
    double height = quiet ? .005 : !strong ? .015 : music.drop ? .07 : .04;
    if (!quiet && (slot == 5 || slot == 8 || slot == 17 || slot == 20 ||
                   slot == 22 || slot == 27))
      height += strong ? .04 : .025;
    return {pose, reverse, 0., height * pulse};
  }
  if (dance == 1 && shuffleSteps) {
    // Four beats per row. Hold gestures through the quarter beat while
    // slide and lift continue at display cadence.
    static constexpr int shuffle[][8] = {
        {0, 1, 2, 3, 48, 49, 50, 51},   // running man into salute
        {56, 57, 58, 57, 59, 1, 9, 3},  // heel dig and backward curl
        {52, 53, 54, 6, 55, 7, 5, 4},   // reach, cross, open
        {60, 61, 62, 63, 7, 6, 54, 55}, // head touch to arm sweep
        {56, 57, 58, 51, 0, 1, 50, 3},  {48, 49, 2, 3, 59, 57, 58, 51},
        {55, 53, 61, 60, 63, 62, 6, 4}, {12, 13, 14, 24, 25, 26, -28, -14}};
    static constexpr int soft[] = {5, 4, 6, 7, 60, 61, 6, 4,
                                   7, 6, 5, 4, 55, 53, 6, 4};
    int row = (beat / 4) % 8;
    // Reserve the arms-out spin for the final bar of a 128-beat phrase.
    if (row == 7 && (!allowSpin || (turns && beat % 128 < 124)))
      row = (beat / 32) * 2;
    cue = quiet ? soft[beat % 16] : shuffle[row % 8][(tick / 2) % 8];
    // Face into each glide. Reverse the next cycle's gestures as well.
    if (((beat + 2) / 4 + beat / 32) % 2)
      cue = -cue - 1;
    lift = (quiet ? .005 : music.drop ? .036 : strong ? .024 : .014) * pulse;
  } else if (dance == 3 || (dance == 0 && (beat / 4) % 4 == 3)) {
    const auto &moves =
        extended && (music.drop || (beat / 8) % 2) ? pop : groove;
    cue = quiet ? 16 + beat % 2 : moves[int(b * 2) % (strong ? 16 : 8)];
    lift = .01 * pulse;
  } else if (extended && (dance == 2 || freestyleKick)) {
    // Keep the phrase clock running through changes in intensity.
    const int phrase = dance == 2 ? beat / 4 : beat / 16;
    if (quiet)
      cue = build[beat % 32];
    else if (!strong)
      cue = build[int(b * 2) % 32];
    else
      cue = jump[phrase % 8][tick % 16];
    if ((phrase / 8) % 2)
      cue = -cue - 1;
    lift = (quiet ? .006 : music.drop ? .075 : strong ? .042 : .018) * pulse;
    if (strong) {
      // Carry takeoff and landing across adjacent keys, including bar lines.
      for (int key = tick - 1; key <= tick + 1; ++key) {
        if (key < 0 || (dance == 0 && key / 16 != tick / 16))
          continue;
        int pose = jump[(dance == 2 ? key / 16 : phrase) % 8][key % 16];
        if (pose < 0)
          pose = -pose - 1;
        if (pose != 32 && pose != 41 && pose != 47)
          continue;
        double t = qBound(0., std::abs(4 * b - key - .5) - .5, 1.);
        double arc = 1 - t * t * (3 - 2 * t);
        lift = qMax(lift, (pose == 41 ? .045 : .105) * arc);
      }
    }
  } else if (quiet) {
    cue = taps[beat % 4];
  } else if (dance == 2 || freestyleKick) {
    cue = strong ? kicks[tick % 16] : (phase < .5 ? 10 : 3);
    if ((beat / 4) % 2)
      cue = -cue - 1;
    lift = (music.drop ? .075 : strong ? .045 : .018) * pulse;
  } else if (!strong) {
    cue = cross[int(b * 2) % 8];
    lift = .012 * pulse;
  } else if (beat % 8 >= 6 || (music.drop && beat % 4 >= 2)) {
    cue = turn[tick % 8];
  } else if ((beat / 2) % 4 == 1) {
    cue = cross[tick % 8];
  } else {
    cue = run[tick % 8];
    if ((beat / 4) % 2)
      cue = -cue - 1;
    lift = .024 * pulse;
  }
  return {31 + (cue < 0 ? -cue - 1 : cue), cue < 0, slide, lift};
}

// Quiet syncopation can look like four hits over three established beats.
// Keep a separate headbang phase so the other dancers still use the raw grid.
struct HeadbangClock {
  double last = -1, phase = 0, tempo = 0;
  double heldBeats = 0;
  bool guarding = false, metalDrive = false;
  Motion motion = Motion::Rest;
  Beat advance(Beat music) {
    const double input = music.songBeat, delta = input - last;
    // Above the ordinary range, dense kicks can keep bass energy
    // almost continuous, suppressing the usual pulse contrast.
    const bool strong = music.drop || music.motion == Motion::Dance ||
                        music.bassPulse || (music.bpm > 180 && music.metalDrive);
    const int before = int(phase + .035);
    const bool reset = last < 0 || delta < 0 || delta > 1 || tempo <= 0;
    // If the quiet section introduced a 4:3 subdivision, give the
    // returning kick a few beats to confirm the faster grid.
    const bool subdivision = !reset && std::abs(music.bpm / tempo - 4. / 3.) < .045;
    if (!subdivision || !strong)
      heldBeats = 0;
    if (!subdivision)
      guarding = false;
    else if (!strong)
      guarding = true;
    else if (guarding)
      heldBeats += delta;
    if (reset) {
      phase = input;
      tempo = music.bpm;
    } else if (guarding && heldBeats < 6) {
      phase += delta * tempo / music.bpm;
    } else {
      tempo = music.bpm;
      phase += delta;
      // Rejoin on the nearest beat without skipping a recovery frame.
      phase += std::clamp(std::remainder(input - phase, 1.), -.15 * delta,
                          .15 * delta);
    }
    last = input;
    if (reset || int(phase + .035) != before) {
      motion = strong ? Motion::Dance : music.motion;
      metalDrive = music.metalDrive;
    }
    music.metalDrive = metalDrive;
    // Allow a newly heard kick just after the beat boundary to land
    // immediately. Never restart a swing during recovery.
    const double progress = phase + .035 - std::floor(phase + .035);
    if (music.kickEntrance && tempo >= 128 && tempo < 160 && progress < .14)
      motion = Motion::Dance;
    music.songBeat = phase;
    music.bpm = tempo;
    music.motion = motion;
    music.drop = false;
    return music;
  }
};

// Count sustained dance sections, not individual kick transients. A short
// dip keeps the current phrase, a full breakdown sets up a new entrance.
struct WaveClock {
  double start = -1, lastStrong = -1, last = -1;
  int section = -1;
  int advance(const Beat &music) {
    const double b = music.songBeat;
    if (b < last || b - last > 2)
      *this = {};
    last = b;
    if (music.motion == Motion::Dance || music.drop || music.bassPulse) {
      if (start < 0 || b - lastStrong >= 8) {
        start = std::floor(b);
        ++section;
      } else if (music.bassPulse && b - lastStrong >= 2 && b - start >= 32) {
        // A new kick phrase after a short break restarts the movement
        // without counting a full breakdown.
        start = std::floor(b);
      }
      lastStrong = b;
    }
    if (start < 0 || b - lastStrong >= 1)
      return -1;
    // Alternate the opening motif after a breakdown, then return to hips.
    const int phrase = int(b - start) / 32;
    if (section % 2)
      return phrase % 3 == 0 ? 2 : 0;
    return phrase % 2;
  }
};

inline Step dashWave(const Beat &music, int motif) {
  const int tick = int(music.songBeat * 4);
  // A full shoulder circle takes two beats, tilting on alternate beats.
  if (motif < 0)
    return {175 + (tick + 2) % 8, false, 0., 0.};
  static constexpr int hips[] = {10, 11, 12, 13, 14, 15, 8, 9};
  // Hold the arms through the beat and release through the same shoulder.
  static constexpr int loose[] = {20, 20, 21, 20, 16, 19, 16, 20};
  static constexpr int raised[] = {16, 17, 18, 19, 23, 22, 21, 16};
  if (!motif)
    return {175 + hips[tick % 8], false, 0., 0.};
  int key = (motif == 1 ? loose : raised)[(tick / 2) % 8];
  return {175 + key, (tick / 16) % 2 != 0, 0., 0.};
}

// Stateless gallery preview.
inline Step dashWave(const Beat &music) {
  return dashWave(music, music.motion == Motion::Dance || music.drop
                             ? int(music.songBeat / 4) % 3 : -1);
}

// All offsets share the song clock. Land the downward whip and each hip
// change on the beat; draw the recovery between hits.
inline Step bonusDance(const Beat &music, int dance, bool singleAccent = false) {
  double b = music.songBeat;
  bool quiet = music.motion == Motion::Rest && !music.drop;
  bool strong = music.motion == Motion::Dance || music.drop;
  if (dance == 7) {
    // Keep the arms down for the entire cycle. Keys 4–6 raise the
    // hands and have no matching recovery for the compact motion.
    // Lead the hit slightly, then give the rise and backswing more time
    // than the final snap down. Keep the softer nod on the same clock.
    double cycle = b + .035;
    int beat = int(cycle);
    double phase = cycle - beat;
    int stage = phase < .22 ? 0 : phase < .52 ? 1 : phase < .82 ? 2 : 3;
    // Keep the same downstroke and lift. Let the hair follow through
    // at the crest, then settle upright before folding forward again.
    // Skip the deep arch (2), which reads as a second hit.
    if (strong && !singleAccent && music.bpm >= 128 && music.bpm < 160) {
      int key = phase < .28 ? 0 : phase < .47 ? 1 : phase < .66 ? 3
                                : phase < .82 ? 7 : 1;
      return {143 + key, false, 0., 0.};
    }
    if (strong && music.bpm >= 160) {
      static constexpr int compact[] = {0, 1, 7, 1};
      return {143 + compact[stage], false, 0., 0.};
    }
    // At fast tempos a three-beat hold looks frozen before the drop.
    // Alternate the two soft poses without introducing a full downstroke.
    const int nodPeriod = music.bpm >= 160 ? 2 : 4;
    int key = quiet ? (beat % nodPeriod == 0 ? 1 : 7)
                    : strong ? stage
                             : (phase < .5 ? 1 : 7);
    return {143 + key, false, 0., 0.};
  }
  // Open hands, flap, cross center and settle into the opposite hip.
  static constexpr int sway[] = {0, 1, 2, 7, 4, 5, 6, 3};
  static constexpr int soft[] = {3, 2, 7, 6};
  int key = quiet ? soft[int(b) % 4] : sway[int(b * 4) % 8];
  return {151 + key, false, 0., 0.};
}

// The hands stay raised throughout. Only the torso and hair change
// direction between impacts. The head clock gates intensity on the beat.
inline Step metalDance(const Beat &music) {
  const double cycle = music.songBeat + .035;
  const int beat = int(cycle);
  const double phase = cycle - beat;
  int key;
  if (music.motion == Motion::Dance || music.drop || music.metalDrive) {
    const bool fast = music.bpm >= 160;
    key = phase < .24 ? 0 : phase < .46 ? 1 : phase < .69 ? 2
          : phase < .84 && !fast ? (beat % 2 ? 3 : 4) : 5;
  } else {
    // Gentle side-to-side nod while waiting for the next kick phrase.
    key = phase < .5 ? (beat % 2 ? 6 : 7) : 4;
  }
  return {199 + key, false, 0., 0.};
}

inline Step freestyle(const Beat &music, int frames) {
  double b = music.songBeat;
  int beat = int(b);
  double phase = b - beat;
  bool quiet = music.motion == Motion::Rest && !music.drop;
  bool strong = music.motion == Motion::Dance || music.drop;
  if (frames >= 199 && quiet && (beat / 4) % 2 == 0)
    return {175 + int(b * 2) % 8, false, 0., 0.};
  Step step = footwork(music, 1, true, true, frames >= 175, /*allowSpin=*/false);
  // Arrive on beat two, hold one beat for a hit, then ease into the
  // return glide. Keep the same travel curve across energy changes.
  double t = qBound(0., ((beat + 2) % 4 + phase - 1.) / 3., 1.);
  double travel = .095 * ((beat + 2) / 4 % 2 ? -1 : 1) *
                  std::cos(t * 3.14159265);
  if (!quiet) {
    enum Accent { Dab, Kick, Pop, Sweep, Lock, Whip, Cross };
    static constexpr Accent accents[] = {
        Dab, Kick, Pop, Sweep, Cross, Lock, Whip, Dab,
        Kick, Pop, Sweep, Cross, Lock, Pop, Dab, Whip};
    int bar = beat / 4;
    Accent accent = accents[bar % 16];
    if (frames < 159 && accent == Whip)
      accent = Sweep;
    if (!strong && (accent == Kick || accent == Cross || accent == Whip))
      accent = Pop;
    bool reverse = (bar + bar / 16) % 2;
    int slot = beat % 4;
    // Insert a single hit between two moving steps. Short lead-ins and
    // releases connect the planted gestures to the running man.
    if (accent == Dab && slot == 2) {
      Beat hit = music;
      hit.songBeat = (bar / 2 + bar / 16) % 2 + phase;
      step = armDance(hit, 4);
    } else if ((accent == Kick || accent == Cross) && slot == 2) {
      static constexpr int kicks[][4] = {{8, 9, 29, 30}, {36, 34, 35, 38},
                                        {42, 43, 41, 40}, {10, 9, 11, 31}};
      int row = accent == Cross ? 1 : (bar / 2) % 4;
      step = {31 + kicks[row][int(phase * 4)], reverse, 0.,
              .028 * std::sin(phase * 3.14159265)};
    } else if (accent == Whip && slot == 2) {
      step = bonusDance(music, 7, /*singleAccent=*/true);
      step.reverse = reverse;
    } else if ((accent == Pop || accent == Sweep || accent == Lock) &&
               (slot == 1 || slot == 2)) {
      static constexpr int path[][4] = {
          {47, 51, 52, 50}, {48, 49, 54, 47},       // groove
          {127, 130, 128, 134}, {131, 132, 133, 134}, // Industrial
          {103, 104, 105, 110}, {110, 107, 108, 104}}; // Tecktonik
      int row = (accent == Pop ? 0 : accent == Sweep ? 2 : 4) +
                (bar / 4 + bar / 16) % 2;
      step = {path[row][(slot - 1) * 2 + int(phase * 2)], reverse, 0., 0.};
    }
  }
  step.slide = travel;
  return step;
}
