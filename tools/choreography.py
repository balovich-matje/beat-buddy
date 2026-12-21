"""Sheet order is part of the BBP1 format. Keep in sync with native/footwork.h."""

# Four cells per row, read left to right. Only the last base cell is unused.
SHEETS = [
    ("Base · movement",
     "neutral stand | walking step | running stride | standing back view",
     "tucked jump | landing | relaxed idle | eyes closed nod"),
    ("Base · travel",
     "heel out | cross step | glide | lifted knee",
     "foot plant | long stride | dash | crouch before jump"),
    ("Base · gestures",
     "takeoff | descending | lean | point up",
     "hands up | fold arms | pivot | profile"),
    ("Base · finishes",
     "twirl | star leap | low crouch | cheer",
     "dab to screen right | bent elbows easing right | centered fists at chest | spare relaxed pose"),
    ("Freestyle and Shuffle · running man then front-facing heel-toe",
     "stride left | compress with knee up | high knee | bent knee sliding back",
     "feet together | right heel out | toe crosses in front | foot opens sideways"),
    ("Freestyle and Jumpstyle · kicks then turn with arms extended",
     "straight front kick left | knee recoils | low front heel tap | heel flicks behind",
     "front T pose | three-quarter left | left profile | back view"),
    ("Groove · chest pops facing front",
     "hands on hips | knee bounce | shoulder hit fists up | fold arms",
     "fists at chest | one fist overhead | both arms in V | arms wide"),
    ("Freestyle and Jumpstyle · finish the spin then kick back",
     "rear three-quarter left arms out | back arms out | rear three-quarter right | right profile",
     "left profile knee up | kick behind | heel curl | land softly"),
    ("Jumpstyle · crossover and heel taps",
     "airborne front kick | knee recoil | low crossing heel | cross feet",
     "front heel dig | curl heel back | knee out | open landing"),
    ("Jumpstyle · scissors and pivot",
     "back flick | airborne scissor stride | forward heel | high knee",
     "back view side kick | profile knee up | back crossed feet | compact airborne tuck"),
    ("Shuffle · salute and reach",
     "long stride punch left | compress fists in | knee up with salute | heel back salute",
     "diagonal reach heel tap | cross step arm out | knee lift arms folded | open arms and feet"),
    ("Shuffle · heel dig and sweep",
     "heel dig arms back | dip arms low | heel curls back arms forward | running recovery",
     "head touch side tap | head touch crossed feet | weight shift arms scoop | both arms sweep right"),
    ("Dab · close feet with toe pivots, tuck face into bent elbow, independent left and right drawings",
     "dab right | snap right hair trailing left | right dab soft knee dip | release toward center from right",
     "dab left | snap left hair trailing right | left dab soft knee dip | release toward center from left"),
    ("Tecktonik · articulate wrists and keep forearms proportional",
     "arms crossed high | parallel forearms stacked | hand behind head | elbow out wrist down",
     "frame head elbows wide | one hand at head other reaches | angular Z arms | diagonal arm sweep"),
    ("Industrial · narrow planted stance with torso twists",
     "upright guard arms low | crossed forearms | forearm across face | arms spread low",
     "boxing guard | straight punch left | chest arched back | downward strike"),
    ("Industrial · planted rotation and wind-up",
     "wrists low together | profile thrust left | back view arms wide | right profile arms behind",
     "fists at temples | wrists cross overhead | arch back fists at waist | head bowed arms down"),
    ("Industrial · transfer weight then recover to narrow guard",
     "guard heel up | pivot punch right | brief lunge punch left | rebound guard toe tap",
     "low scoop knees soft | open sweep with side tap | both fists swing right torso tilted | crossed high guard"),
    ("Industrial · headbang and turning follow-through",
     "step fists at temples | reach up arch back | snap forward hair flying | recover bent slightly heel up",
     "cross step arms across chest | right profile punch | rear pivot arms wide hair trailing | open arms face left"),
    ("Headbanging · planted feet, side view, hair follows the head",
     "deep bow hair down | halfway up hair over face | arch back chin up | snap forward hair flying up",
     "downward whip hands rock horns | rise fists up | arch back hands rock horns | relaxed nod"),
    ("Caramelldansen · smiling, narrow feet, both palms beside head like bunny ears",
     "hips left hands open | hips left wrists flap down | center hands open | soft knees leaning left",
     "hips right hands open | hips right wrists flap down | center dip wrists down | soft knees leaning right"),
]


TURN_SHEETS = [
    ("Jumpstyle · back view",
     "rear diagonal heel flick | knee bent | outward kick | crossed landing",
     "back side kick | recoil | heel curl | narrow landing"),
    ("Jumpstyle · diagonal and pivot",
     "diagonal leg sweep | ankle cross | high twisting knee | plant",
     "profile heel tap | rear quarter knee rise | back tuck | rear diagonal kick"),
]


def plan(turns=False):
    for number, (title, top, bottom) in enumerate(SHEETS + (TURN_SHEETS if turns else []), 1):
        cells = top.split(" | ") + bottom.split(" | ")
        if len(cells) != 8:
            raise ValueError(title)
        yield number, title, cells[:7 if number == 4 else 8]
