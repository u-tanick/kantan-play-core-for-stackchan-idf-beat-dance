#ifndef BEAT_DANCE_PACKET_H
#define BEAT_DANCE_PACKET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BEAT_DANCE_MAGIC_0 0xBD
#define BEAT_DANCE_MAGIC_1 0x01

// Event types (0..4 legacy compatible; 5..8 KANTAN Sampler Phase 1 & Phase 2)
typedef enum {
    BEAT_EVENT_TICK           = 0, // Tempo / beat / bar heartbeat tick
    BEAT_EVENT_NOTE_ON        = 1, // Synth / MIDI NoteOn
    BEAT_EVENT_NOTE_OFF       = 2, // Synth / MIDI NoteOff
    BEAT_EVENT_MOTION_TRIGGER = 3, // Explicit motion trigger
    BEAT_EVENT_STOP           = 4, // Transport / all-audio stop
    BEAT_EVENT_ENVELOPE       = 5, // Phase 1 (#1): 3-bus audio envelope (~25-30 Hz) + key/minor mood
    BEAT_EVENT_PAD_HIT        = 6, // Phase 1 (#2): 12 drum pads + velocity or Voice one-shot shout
    BEAT_EVENT_FX             = 7, // Phase 2 (#3): DJ FX (Scratch lever / Gater strobe)
    BEAT_EVENT_SECTION        = 8, // Phase 2 (#5): Loop Section (S1-S4) pending/commit
} beat_event_type_t;

// Instrument / trigger part IDs
typedef enum {
    BEAT_PART_MASTER          = 0, // Whole mix / transport
    BEAT_PART_CHORD           = 1, // Chord part
    BEAT_PART_BASS            = 2, // Bass part
    BEAT_PART_MELODY          = 3, // Melody / vocal part
    BEAT_PART_DRUM_KICK       = 4, // Drum pad: Kick (pad 0)
    BEAT_PART_DRUM_SNARE      = 5, // Drum pad: Snare / Clap / Rim (pads 1..3)
    BEAT_PART_DRUM_HIHAT      = 6, // Drum pad: Hi-Hat / Shaker (pads 7, 8, 11)
    BEAT_PART_DRUM_OTHER      = 7, // Drum pad: Tom / Crash / Ride / Explosion (pads 4..6, 9..10)
    BEAT_PART_SAMPLER_PAD     = 8, // General Sampler Pad trigger
    BEAT_PART_VOICE_SHOT      = 9, // Built-in Voice one-shot ("HEY!", "YEAH!", "GO!", etc.)
} beat_part_id_t;

// Built-in Voice one-shot IDs (carried in note_number when part_id == BEAT_PART_VOICE_SHOT)
typedef enum {
    BEAT_VOICE_NONE    = 0,
    BEAT_VOICE_1       = 1, // "ONE!"
    BEAT_VOICE_2       = 2, // "TWO!"
    BEAT_VOICE_3       = 3, // "THREE!"
    BEAT_VOICE_4       = 4, // "FOUR!"
    BEAT_VOICE_GO      = 5, // "GO!"
    BEAT_VOICE_HEY     = 6, // "HEY!"
    BEAT_VOICE_YEAH    = 7, // "YEAH!"
    BEAT_VOICE_HAI     = 8, // "HAI!"
    BEAT_VOICE_GENERIC = 9, // Generic vocal / voice shot
} beat_voice_id_t;

// Recommended motion cue
typedef enum {
    BEAT_MOTION_NONE          = 0,
    BEAT_MOTION_NOD           = 1, // Pitch nod
    BEAT_MOTION_SWING         = 2, // Yaw side-snap / swing
    BEAT_MOTION_BOUNCE        = 3, // Punchy beat bounce
    BEAT_MOTION_SING          = 4, // Wide mouth shout / vocal
    BEAT_MOTION_CRASH         = 5, // Excited look-up / accent
} beat_motion_id_t;

// Recommended LED cue
typedef enum {
    BEAT_LED_NONE             = 0,
    BEAT_LED_FLASH_WHITE      = 1, // Kick / strong beat pulse
    BEAT_LED_FLASH_COLOR      = 2, // Snare / accent color flash
    BEAT_LED_RAINBOW          = 3, // Crash / hype rainbow burst
    BEAT_LED_BREATH           = 4, // Gentle breath
} beat_led_pattern_t;

// Phase 2+ FX kinds (carried in part_id when event_type == BEAT_EVENT_FX)
typedef enum {
    BEAT_FX_NONE              = 0,
    BEAT_FX_SCRATCH           = 1, // Right-side lever DJ scratch
    BEAT_FX_GATER             = 2, // Grid-synced gater strobe
    BEAT_FX_FILTER            = 3,
    BEAT_FX_CRUSHER           = 4,
    BEAT_FX_REPEAT            = 5,
    BEAT_FX_SPEED             = 6, // Step 2: Master turntable speed/pitch (vel: 128=1.00x, >128=up, <128=down)
} beat_fx_kind_t;

// Bitfield helpers for key_mood byte:
//   bit 7: minor (1 = Minor, 0 = Major)
//   bit 6: valid (1 = key/minor known, 0 = unknown)
//   bits 0..3: musical key (0=C .. 11=B)
#define BEAT_KEY_MOOD_PACK(valid, minor, key) \
    ((uint8_t)(((valid) ? 0x40u : 0x00u) | ((minor) ? 0x80u : 0x00u) | ((uint8_t)(key) & 0x0Fu)))
#define BEAT_KEY_MOOD_IS_VALID(v) (((v) & 0x40u) != 0)
#define BEAT_KEY_MOOD_IS_MINOR(v) (((v) & 0x80u) != 0)
#define BEAT_KEY_MOOD_KEY(v)      ((uint8_t)((v) & 0x0Fu))

// 3-Tier Synchronized Dance Mode (packed in flags bits 6..7; 0 is backward-compatible default)
typedef enum {
    DANCE_MODE_SWAY           = 0, // Baseline only: calm horizontal sway
    DANCE_MODE_FIGURE8        = 1, // 1 custom 90s page active: silky Figure-8 Lissajous
    DANCE_MODE_VHOP           = 2, // Voice Loop OR EFCT OR >=2 custom pages: high-energy V-Hop
} beat_dance_mode_t;

// Flags byte bit definitions
#define BEAT_FLAG_PLAYING         0x01u
#define BEAT_FLAG_AUDIO_BEAT      0x02u
#define BEAT_FLAG_LIVE_HIT        0x04u
#define BEAT_FLAG_ACCENT          0x08u // CLAP / CRASH / Top-Row upward head-pop accent
#define BEAT_FLAG_SECTION_SHIFT   4u
#define BEAT_FLAG_SECTION_MASK    0x30u
#define BEAT_FLAG_DANCE_SHIFT     6u
#define BEAT_FLAG_DANCE_MASK      0xC0u
#define BEAT_FLAG_PACK_DANCE(m)   ((uint8_t)(((uint8_t)(m) & 0x03u) << BEAT_FLAG_DANCE_SHIFT))
#define BEAT_FLAG_GET_DANCE(f)    ((uint8_t)(((uint8_t)(f) & BEAT_FLAG_DANCE_MASK) >> BEAT_FLAG_DANCE_SHIFT))

#pragma pack(push, 1)
typedef struct {
    uint8_t  magic[2];       // [0..1] 0xBD, 0x01
    uint8_t  target_id;      // [2]    0: Broadcast, 1..N: specific Stack-chan ID
    uint8_t  event_type;     // [3]    beat_event_type_t
    uint8_t  part_id;        // [4]    PAD_HIT: beat_part_id_t | ENVELOPE: key_mood | FX: beat_fx_kind_t | SECTION: section_idx
    uint8_t  note_number;    // [5]    PAD_HIT: drum pad 0..11 or beat_voice_id_t | ENVELOPE: beat_env(0..255) | TICK: step(0..63) | FX: active
    uint8_t  velocity;       // [6]    PAD_HIT: velocity(1..127) | ENVELOPE: parts_env(0..255) | TICK: key_mood | FX: intensity/dir
    uint8_t  motion_id;      // [7]    PAD_HIT: beat_motion_id_t | ENVELOPE: music_env(0..255)
    uint16_t bpm_x10;        // [8..9] BPM * 10 (e.g. 1200 = 120.0 BPM; 0 = unknown)
    uint8_t  led_pattern;    // [10]   PAD_HIT: beat_led_pattern_t | ENVELOPE: step_phase(0..63)
    uint8_t  led_color_idx;  // [11]   PAD_HIT: color idx | ENVELOPE: limiter_duck(0..255)
    uint16_t seq_num;        // [12..13] Packet sequence number
    uint8_t  flags;          // [14]   BEAT_FLAG_* (playing, audio_beat, live_hit, section 0..3)
    uint8_t  extra;          // [15]   PAD_HIT: raw pad 0..11 | SECTION: 1=pending, 0=commit
} beat_dance_packet_t;
#pragma pack(pop)

#ifdef __cplusplus
static_assert(sizeof(beat_dance_packet_t) == 16, "beat_dance_packet_t must be 16 bytes");
#endif

// Step 6: Lightweight ESP-NOW Ch 1 wireless discovery protocol (distinct magic + 20-byte size
// so BeatDance 16B packets and official 8B Pose packets never collide).
#define BEAT_DISCO_MAGIC_0 0xBD
#define BEAT_DISCO_MAGIC_1 0xD1
#define BEAT_DISCO_VERSION 1

typedef enum {
    BEAT_DISCO_SCAN_REQ      = 1, // KANTAN Play core -> Broadcast FF:FF:FF:FF:FF:FF
    BEAT_DISCO_SCAN_ANNOUNCE = 2, // Stack-chan -> Broadcast (after 15..120ms MAC-seeded jitter)
} beat_disco_type_t;

#pragma pack(push, 1)
typedef struct {
    uint8_t  magic[2];     // [0..1] 0xBD, 0xD1
    uint8_t  type;         // [2]    beat_disco_type_t (1=SCAN_REQ, 2=SCAN_ANNOUNCE)
    uint8_t  version;      // [3]    BEAT_DISCO_VERSION (1)
    uint32_t scan_nonce;   // [4..7] Scan session ID echoed by announcer
    uint8_t  mac[6];       // [8..13] Wi-Fi STA MAC of announcer (or requester in SCAN_REQ)
    char     label[4];     // [14..17] Last 4 uppercase hex chars of MAC (e.g. "C9A8")
    uint8_t  face_style;   // [18]   Current face_style (0..8)
    uint8_t  face_color;   // [19]   Current face_color (0..7)
} beat_disco_packet_t;
#pragma pack(pop)

#ifdef __cplusplus
static_assert(sizeof(beat_disco_packet_t) == 20, "beat_disco_packet_t must be 20 bytes");
}
#endif

#endif // BEAT_DANCE_PACKET_H
