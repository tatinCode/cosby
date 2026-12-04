// Types for the Cosby script API (editor autocomplete only; scripts are plain JavaScript).
// Keep in sync with js_bridge, js_sprite_proxy, js_beatmap and the bootstrap in script_host.cpp.
//
// Scripts are JavaScript modules, run in strict mode, starting from the
// project's script file. Other files in the scripts folder (and its
// subfolders) are shared with export/import:
//
//     // fx/stars.js
//     export function star(x, y) { return SceneApi.sprite("star.png", { x, y }); }
//
//     // main.js
//     import { star } from "./fx/stars.js";
//     star(320, 240);
//
// Paths are relative to the importing file and must stay inside the
// scripts folder. SceneApi, print and the other globals here need no import.

/**
 * Easing curve: one of osu!'s 35, by name (any case) or by osu!'s number
 * (0-34). "In"/"Out" are osu!'s old names for QuadIn/QuadOut. Unknown names
 * stop the script with an error.
 */
type CosbyEasing =
    | "Linear" | "Out" | "In"
    | "QuadIn" | "QuadOut" | "QuadInOut"
    | "CubicIn" | "CubicOut" | "CubicInOut"
    | "QuartIn" | "QuartOut" | "QuartInOut"
    | "QuintIn" | "QuintOut" | "QuintInOut"
    | "SineIn" | "SineOut" | "SineInOut"
    | "ExpoIn" | "ExpoOut" | "ExpoInOut"
    | "CircIn" | "CircOut" | "CircInOut"
    | "ElasticIn" | "ElasticOut" | "ElasticHalfOut" | "ElasticQuarterOut" | "ElasticInOut"
    | "BackIn" | "BackOut" | "BackInOut"
    | "BounceIn" | "BounceOut" | "BounceInOut"
    | number;

/**
 * When a trigger fires: "Passing", "Failing", or "HitSound" plus optional
 * sample set, additions sample set, addition and custom sample set number,
 * e.g. "HitSoundClap", "HitSoundSoftWhistle", "HitSoundDrumNormalFinish1".
 */
type CosbyTrigger =
    | "Passing" | "Failing" | "HitSound"
    | "HitSoundWhistle" | "HitSoundFinish" | "HitSoundClap"
    | "HitSoundNormal" | "HitSoundSoft" | "HitSoundDrum"
    | (string & {});

/** Storyboard layer (case-insensitive). Unknown names stop the script with an error. */
type CosbyLayer = "Background" | "Foreground" | "Pass" | "Fail" | "Overlay" | (string & {});

/**
 * Sprite origin (case-insensitive). "Centre", "Middle" and "CenterCenter"
 * also mean "Center". Unknown names stop the script with an error.
 */
type CosbyOrigin =
    | "TopLeft" | "TopCenter" | "TopRight"
    | "CenterLeft" | "Center" | "CenterRight"
    | "BottomLeft" | "BottomCenter" | "BottomRight"
    | "Centre" | "Middle" | "CenterCenter"
    | (string & {});

type CosbyVec2 = [number, number];
type CosbyRgb = [number, number, number];

interface CosbySpriteOptions {
    /** Default "Foreground". */
    layer?: CosbyLayer;
    /** Default "Center". */
    origin?: CosbyOrigin;
    /** Default [320, 240]. */
    position?: CosbyVec2;
    /** Overrides position[0]. */
    x?: number;
    /** Overrides position[1]. */
    y?: number;
    /** Label shown in the timeline instead of the file name. */
    name?: string;
}

interface CosbyAnimationOptions extends CosbySpriteOptions {
    /** Number of frames, at least 1. */
    frameCount: number;
    /** Milliseconds per frame, above 0. */
    frameDelay: number;
    /** Default "LoopForever". "LoopOnce" stops on the last frame. */
    loopType?: "LoopForever" | "LoopOnce";
}

/** 0-255 per channel, or "#rrggbb" / "#rgb". */
type CosbyTextColor = CosbyRgb | `#${string}`;

interface CosbyTextOptions extends CosbySpriteOptions {
    /**
     * A font file in the project's assets/ (or the beatmap folder), like
     * "fonts/title.ttf", or the name of an installed font, like "Arial".
     * A font file goes with the project; an installed font only works on
     * computers that have it. Default: the system's font.
     *
     * Characters the font doesn't have are drawn in another installed font
     * that has them, or as empty boxes if none has; either gives a warning
     * on the line. A font with every character needed (e.g. a Japanese font
     * for "Hello 世界") makes the text the same on every computer.
     */
    font?: string;
    /** Font size in storyboard pixels (the playfield is 480 tall). Default 32. */
    size?: number;
    /** Default white, so color() commands can tint it. */
    color?: CosbyTextColor;
    /** Default false. */
    bold?: boolean;
    /** Default false. */
    italic?: boolean;
    /** Around the letters. */
    outline?: {
        /** Pixels. Default 2. */
        width?: number;
        /** Default black. */
        color?: CosbyTextColor;
    };
    /** Behind the letters (and the outline). */
    shadow?: {
        /** Offset in pixels. Default 2. */
        x?: number;
        /** Offset in pixels. Default 2. */
        y?: number;
        /** Default black. */
        color?: CosbyTextColor;
        /** 0-1. Default 0.5. */
        opacity?: number;
    };
    /** Extra pixels between letters; below 0 brings them closer. Default 0. */
    letterSpacing?: number;
    /** Of the lines of a text with "\n" in it. Default "center". */
    align?: "left" | "center" | "right";
}

interface CosbySampleOptions {
    /** Default "Foreground". Not "Overlay". Fail/Pass play only in that state. */
    layer?: "Background" | "Foreground" | "Pass" | "Fail";
    /** 0-100. Default 100. */
    volume?: number;
}

interface CosbyTimed {
    /** Milliseconds. Default 0. */
    startTime?: number;
    /** Milliseconds. Default 0. */
    endTime?: number;
}

interface CosbyEased extends CosbyTimed {
    /** Default "Linear". */
    easing?: CosbyEasing;
    /** Milliseconds, not before startTime. Default startTime (an instant change). */
    endTime?: number;
}

interface CosbyValueCommand extends CosbyEased {
    startValue?: number;
    endValue?: number;
}

interface CosbyMoveCommand extends CosbyEased {
    startPosition?: CosbyVec2;
    endPosition?: CosbyVec2;
    /** Used when startPosition is missing (falls back to x, then 0). */
    startX?: number;
    startY?: number;
    /** Used when endPosition is missing (falls back to the start). */
    endX?: number;
    endY?: number;
    x?: number;
    y?: number;
}

interface CosbyVectorCommand extends CosbyEased {
    /** Default [1, 1]. */
    startValue?: CosbyVec2;
    /** Default [1, 1]. */
    endValue?: CosbyVec2;
}

interface CosbyColorCommand extends CosbyEased {
    /** 0-255 per channel. Default white. */
    startValue?: CosbyRgb;
    /** Defaults to startValue. */
    endValue?: CosbyRgb;
    /** Constant color, used when endValue is missing. */
    r?: number;
    g?: number;
    b?: number;
}

/**
 * Commands of a sprite, loop or trigger. Each returns its target, so calls
 * can be chained. Mistakes stop the script with an error on their line: an
 * unknown option (a typo like "startTim"), a value of the wrong type (a time
 * of "1000" or undefined), or an endTime before the startTime.
 */
interface CosbyCommands {
    /** Opacity, 0-1. Default 0 → 0. */
    fade(command: CosbyValueCommand): this;
    fade(easing: CosbyEasing, startTime: number, endTime: number, startValue: number, endValue: number): this;

    move(command: CosbyMoveCommand): this;
    move(easing: CosbyEasing, startTime: number, endTime: number,
        startX: number, startY: number, endX: number, endY: number): this;

    /** Horizontal position. Defaults to the sprite's x. */
    moveX(command: CosbyValueCommand): this;
    /** Vertical position. Defaults to the sprite's y. */
    moveY(command: CosbyValueCommand): this;

    /** Uniform scale. Default 1 → 1. */
    scale(command: CosbyValueCommand): this;
    scale(easing: CosbyEasing, startTime: number, endTime: number, startValue: number, endValue: number): this;

    /** Separate x/y scale. */
    scaleVec(command: CosbyVectorCommand): this;

    /** Rotation in radians. */
    rotate(command: CosbyValueCommand): this;
    rotate(easing: CosbyEasing, startTime: number, endTime: number, startValue: number, endValue: number): this;

    color(command: CosbyColorCommand): this;
    /** Constant color. */
    color(easing: CosbyEasing, startTime: number, endTime: number, r: number, g: number, b: number): this;

    /** Mirror horizontally. endTime <= startTime makes it permanent from startTime. */
    flipH(command: CosbyTimed): this;
    /** Mirror vertically. endTime <= startTime makes it permanent from startTime. */
    flipV(command: CosbyTimed): this;
    /** Additive blending. endTime <= startTime makes it permanent from startTime. */
    additive(command: CosbyTimed): this;
}

/** A storyboard sprite. */
interface CosbySprite extends CosbyCommands {
    /**
     * Plays the commands added by `body` `count` times in a row (osu!'s L).
     * Their times are relative to `start`; one pass lasts from the earliest
     * command start to the latest end. Loops can't contain loops or triggers.
     * @example s.loop(1000, 8, l => l.fade({ startTime: 0, endTime: 250, startValue: 1, endValue: 0 }))
     */
    loop(start: number, count: number, body: (loop: CosbyCommands) => void): this;

    /**
     * Plays the commands added by `body` each time `trigger` fires between
     * `start` and `end` (osu!'s T); their times are relative to that moment.
     * Triggers need gameplay, so the preview doesn't play them. Triggers with
     * the same `group` (above 0) cancel each other's running commands.
     * @example s.trigger("HitSoundClap", 0, 60000, t => t.scale({ startTime: 0, endTime: 100, startValue: 1.2, endValue: 1 }))
     */
    trigger(trigger: CosbyTrigger, start: number, end: number,
        body: (trigger: CosbyCommands) => void, group?: number): this;
}

interface CosbySceneApi {
    /**
     * Adds a sprite. `path` is relative to the beatmap folder, e.g. "sb/star.png".
     * Cosby looks for it in the project's assets/ folder first, then in the
     * beatmap copy; export copies images from assets/ into the beatmap folder.
     * @example SceneApi.sprite("sb/star.png", { layer: "Foreground", position: [320, 240] })
     */
    sprite(path: string, options?: CosbySpriteOptions): CosbySprite;

    add_sprite(path: string, layer: CosbyLayer, origin: CosbyOrigin, x: number, y: number): CosbySprite;

    /**
     * Adds an animation. Frame files have the frame number before the
     * extension: "sb/flame.png" with 3 frames uses sb/flame0.png,
     * sb/flame1.png and sb/flame2.png. Frames count from the first command.
     * @example SceneApi.animation("sb/flame.png", { frameCount: 8, frameDelay: 50 })
     */
    animation(path: string, options: CosbyAnimationOptions): CosbySprite;

    /**
     * Plays a sound once at `time` (ms). `path` is relative to the beatmap
     * folder, like images. Export copies it; the preview doesn't play it yet.
     * @example SceneApi.sample(1500, "sb/hit.wav", { volume: 70 })
     */
    sample(time: number, path: string, options?: CosbySampleOptions): void;

    /**
     * Adds a text as a sprite. Cosby draws it into an image in the project's
     * generated/ folder (sb/text/...), which export copies like any other.
     * The same text in the same look shares one image. "\n" starts a new line.
     *
     * Images are drawn at twice the size and shown at half, so the text stays
     * sharp when osu! scales the storyboard up; scale() values work as usual.
     * @example
     * SceneApi.text("Chorus", { font: "fonts/title.ttf", size: 48, outline: { width: 3 } })
     *     .fade({ startTime: 1000, endTime: 1500, startValue: 0, endValue: 1 });
     */
    text(text: string, options?: CosbyTextOptions): CosbySprite;

    /**
     * Adds a sprite for each letter of the text (spaces are left out), in
     * the order they're read. Each is centred on where text() would show it,
     * with origin "Center" so it scales and rotates in place; `origin` and
     * `position` place the whole text. Letters that look the same share one image.
     * @example
     * SceneApi.letters("HELLO", { size: 40 }).forEach((letter, i) =>
     *     letter.fade({ startTime: 1000 + i * 80, endTime: 1300 + i * 80, startValue: 0, endValue: 1 }));
     */
    letters(text: string, options?: CosbyTextOptions): CosbySprite[];
}

/**
 * Makes the storyboard: sprites, animations, texts and sounds. Commands on the
 * sprites it returns (fade, move, scale, ...) say what they do and when.
 * Needs no import.
 * @example
 * const star = SceneApi.sprite("sb/star.png", { layer: "Foreground" });
 * star.fade({ startTime: 1000, endTime: 1500, startValue: 0, endValue: 1 });
 */
declare const SceneApi: CosbySceneApi;

/** A stretch of time, in ms. */
interface CosbyTimeRange {
    readonly startTime: number;
    readonly endTime: number;
}

/**
 * A line of the beatmap's [TimingPoints]. Green lines (uninherited: false)
 * show the beat length and meter of the red line they're under.
 */
interface CosbyTimingPoint {
    readonly time: number;
    /** A red line: it sets the BPM. Green lines change slider speed and sounds. */
    readonly uninherited: boolean;
    /** ms per beat. */
    readonly beatLength: number;
    readonly bpm: number;
    /** Beats per measure. */
    readonly meter: number;
    /** Slider speed multiplier of a green line (1 on red lines). */
    readonly sliderVelocity: number;
    readonly sampleSet: "Default" | "Normal" | "Soft" | "Drum";
    readonly sampleIndex: number;
    /** 0-100. */
    readonly volume: number;
    readonly kiai: boolean;
}

/** A note of the beatmap. x and y are osu! pixels (512 x 384 playfield). */
interface CosbyHitObject {
    readonly time: number;
    /** When it ends: the end of a slider, spinner or hold; `time` for circles. */
    readonly endTime: number;
    readonly x: number;
    readonly y: number;
    readonly kind: "circle" | "slider" | "spinner" | "hold";
    /** Starts a combo (the first note and spinners always do). */
    readonly newCombo: boolean;
    /** Which combo it's in, from 0. */
    readonly combo: number;
    /** The number on the circle, from 1. */
    readonly comboNumber: number;
    readonly comboColor: Readonly<CosbyRgb>;
    readonly hitSound: { readonly whistle: boolean; readonly finish: boolean; readonly clap: boolean };
    /** Sliders: how many times it's travelled (1 without repeats). */
    readonly slides?: number;
    /** Sliders: the length of one slide, in osu! pixels. */
    readonly length?: number;
}

/**
 * The project's beatmap (.osu). Without a project it's empty, at 180 BPM.
 * Everything in it is read-only; the lists are sorted by time.
 */
interface CosbyBeatmap {
    readonly title: string;
    readonly titleUnicode: string;
    readonly artist: string;
    readonly artistUnicode: string;
    readonly creator: string;
    /** The difficulty name. */
    readonly version: string;
    readonly source: string;
    readonly tags: readonly string[];
    readonly mode: "osu" | "taiko" | "catch" | "mania";
    /** Where song select starts the song, in ms; -1 when unset. */
    readonly previewTime: number;
    readonly difficulty: {
        readonly hp: number;
        readonly cs: number;
        readonly od: number;
        readonly ar: number;
        readonly sliderMultiplier: number;
        readonly sliderTickRate: number;
    };

    /** The editor's bookmarks, in ms. */
    readonly bookmarks: readonly number[];
    readonly timingPoints: readonly CosbyTimingPoint[];
    readonly hitObjects: readonly CosbyHitObject[];
    /** The beatmap's combo colours, or the default skin's when it has none. */
    readonly comboColors: readonly Readonly<CosbyRgb>[];
    readonly breaks: readonly CosbyTimeRange[];
    /** Kiai sections. One still on at the end of the map ends with the last note. */
    readonly kiai: readonly CosbyTimeRange[];

    /** The BPM at `time` (ms), from the red line in effect, to 6 decimals. */
    bpmAt(time: number): number;

    /** ms per beat at `time`. */
    beatLengthAt(time: number): number;

    /**
     * The nearest beat to `time`, in whole ms, on the same grid as the
     * timeline: `divisor` 1 for beats, 2 for halves, 4 for quarters (1-64).
     * @example Beatmap.snap(12345, 4)
     */
    snap(time: number, divisor?: number): number;

    /**
     * Every beat from `startTime` up to (not including) `endTime`, in whole
     * ms, following BPM changes. `divisor` splits each beat (1-64).
     * @example for (const t of Beatmap.beats(k.startTime, k.endTime)) flash.fade({ startTime: t, endTime: t + 200, startValue: 1, endValue: 0 })
     */
    beats(startTime: number, endTime: number, divisor?: number): number[];
}

/**
 * The project's beatmap: notes, timing points, kiai, breaks, bookmarks,
 * combo colours and metadata, plus helpers to snap to its beats. Read-only;
 * without a project it's empty, at 180 BPM. Needs no import.
 * @example
 * for (const h of Beatmap.hitObjects) {
 *     SceneApi.sprite("sb/ring.png", { x: h.x + 64, y: h.y + 48 })
 *         .fade({ startTime: h.time - 300, endTime: h.time, startValue: 0, endValue: 1 });
 * }
 */
declare const Beatmap: CosbyBeatmap;

/**
 * Prints its arguments to the Output panel, separated by spaces.
 * @example print("notes:", Beatmap.hitObjects.length)
 */
declare function print(...values: any[]): void;

/** log, warn and error all print to the Output panel, like print(). */
declare const console: {
    log(...values: any[]): void;
    warn(...values: any[]): void;
    error(...values: any[]): void;
};
