#pragma once
#include <stdint.h>

#define SAMPLE_RATE 32768
#define TABLE_SIZE  256
#define VOICES      3
#define GBA_CLOCK   16777216

typedef struct {
  uint32_t phase;     // 24.8 fixed
  uint32_t phaseInc;  // 24.8 fixed
  int16_t  amp;       // 0..256
} Voice;

// Tables
extern int8_t  sineTable[TABLE_SIZE];
extern int8_t  userTable[TABLE_SIZE];
extern int8_t  morphTable[TABLE_SIZE];

// Voices
extern Voice   voices[VOICES];

// Controls / params
extern uint8_t morph;         // 0..255
extern uint8_t vibratoOn, tremoloOn, crushOn;
extern uint8_t chordQuality;  // 0:Maj 1:Min 2:Sus2 3:Sus4 4:Dim 5:Dom7 6:Maj7
extern int8_t  keySemitone;   // -24..+24

// Wave edit control points (exposed for UI edit)
extern uint8_t pointsX[16];   // 0..255
extern int8_t  pointsY[16];   // -127..127

void initTables(void);
void rebuildMorph(void);
void rebuildUserFromPoints(void);
void audio_init(void);
void audio_mix_and_push(void);
void setChordHz(float rootHz);
