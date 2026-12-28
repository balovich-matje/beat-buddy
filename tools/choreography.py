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


DASH_SHEETS = [
    ("Dash Wave · folded arms, planted shoulder roll",
     "chin down | tilt left | deep left lean hip right | chin up left",
     "chin up center | chin up right | deep right lean hip left | chin down right"),
    ("Dash Wave · hands on hips, soft knees",
     "center | hip left | hip fully left right heel up | recoil",
     "center dip | hip right | hip fully right left heel up | recover"),
    ("Dash Wave · planted club gestures",
     "fist by shoulder | fist overhead | loose wrist up | hand brushes hair",
     "palms low | hands by shoulders | high V lean | hands behind head"),
]


def plan(turns=False, dash=False, metal=False, glide=False, wheels=False, spins=False, hardjump=False, tricks=False):
    hardjump = hardjump or tricks
    spins = spins or hardjump
    wheels = wheels or spins
    glide = glide or wheels
    metal = metal or glide
    dash = dash or metal
    sheets = SHEETS + (TURN_SHEETS if turns or dash else []) + (DASH_SHEETS if dash else [])
    if metal:
        sheets.append(("Metal · both hands hold horns by shoulders throughout, feet planted",
                       "fold forward hair down | rise hair left | hair flying up | chin back",
                       "settle upright | dive hair right | soft left tilt | soft right tilt"))
    if glide:
        sheets.extend([
            ("Shuffle · left profile glide, head centered, heels exchange",
             "flat foot forward toe behind | slide flat foot inward | pass ankles | flat foot behind toe forward",
             "spare | spare | spare | spare"),
            ("Shuffle · diagonal left pivots above, left profile transfers below",
             "relaxed | cross-step | touch temple | open stance",
             "feet together | toe switch | flat foot forward | heel up behind"),
        ])
    if wheels:
        sheets.append(("Jumpstyle wheels and grabs",
                       "left profile rear ankle grab | left profile back kick | diagonal left knee out | front side kick left",
                       "front crossed landing | diagonal left ankle grab | rear diagonal left grab | rear side kick right"))
    if spins:
        sheets.extend([
            ("Jumpstyle pivot on one boot, other heel curled up, elbows tucked",
             "front | front left diagonal | left profile | back left diagonal",
             "back | back right diagonal | right profile | front right diagonal"),
            ("Jumpstyle combinations",
             "heel dig | airborne cross | low side lunge | high knee fists up",
             "diagonal left high kick | diagonal left toe point | front low side kick | scissor jump")])
    if hardjump:
        sheets.extend([
            ("Hardjump left A", "trail | lift | curl | tuck", "pass | knee | lower | tap"),
            ("Hardjump left B", "split | close | pass | lift", "knee | toe tap | recoil | close"),
            ("Hardjump left C", "pass | lift | curl | hook", "lower | trail | close | switch")])
    if tricks:
        sheets.extend([
            ("Front leg keys", "ankle cross | knee across | leg key | side kick",
             "side chamber | toe in | cross hop | open landing"),
            ("Diagonal left wheel grabs", "heel sweep | catch boot | grab punch | release",
             "knee lift | catch knee | kick | fold"),
            ("Rear wheel", "rear left knee | rear left curl | rear left kick | cross behind",
             "back hop | back kick | back cross | back knee"),
            ("Diagonal left tricks", "scissor | tuck jump | flying kick | land",
             "pointe | cross slide | knee punch | ankle flick")])
    for number, (title, top, bottom) in enumerate(sheets, 1):
        cells = top.split(" | ") + bottom.split(" | ")
        if len(cells) != 8:
            raise ValueError(title)
        yield number, title, cells[:7 if number == 4 else 4 if number == 27 else 8]
