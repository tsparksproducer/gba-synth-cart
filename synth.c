#include "synth.h"
#include <gba.h>
#include <math.h>

int8_t  sineTable[TABLE_SIZE];
int8_t  userTable[TABLE_SIZE];
int8_t  morphTable[TABLE_SIZE];
Voice   voices[VOICES];

uint8_t morph = 0; // 0..255
uint8_t vibratoOn=1, tremoloOn=1, crushOn=0;
uint8_t chordQuality=0;
int8_t  keySemitone=0;

// Exposed control points for wave editing
uint8_t pointsX[16];
int8_t  pointsY[16];

static uint16_t lfoPhase=0;      // 0..65535
static uint8_t  crushHold=0;
static int8_t   crushSample=0;

static inline uint32_t hzToPhaseInc(float hz){
  // 24.8 fixed-point phase over a 256-sample wavetable
  return (uint32_t)((hz * (1u<<24)) / SAMPLE_RATE);
}

void initTables(void){
  // Build sine and initialize user/morph tables
  for(int i=0;i<TABLE_SIZE;i++){
    float t = (2.0f * M_PI * i) / (float)TABLE_SIZE;
    sineTable[i]  = (int8_t)(sin(t) * 120.0f);  // leave headroom
    userTable[i]  = sineTable[i];
    morphTable[i] = sineTable[i];
  }
  // Initialize 16 edit points evenly spaced, baseline 0
  for(int i=0;i<16;i++){ pointsX[i] = (uint8_t)(i * (TABLE_SIZE/15)); pointsY[i]=0; }
}

void rebuildUserFromPoints(void){
  // Linear interpolate userTable across 16 control points
  int p=0;
  for(int x=0;x<TABLE_SIZE;x++){
    while(p<15 && x>pointsX[p+1]) p++;
    int x0=pointsX[p], x1=pointsX[p<15? p+1:p];
    int y0=pointsY[p], y1=pointsY[p<15? p+1:p];
    float a = (x1==x0)? 0.f : (float)(x - x0)/(float)(x1 - x0);
    int y = (int)((1.f-a)*y0 + a*y1);
    if(y>127) y=127; if(y<-127) y=-127;
    userTable[x]=(int8_t)y;
  }
}

void rebuildMorph(void){
  for(int i=0;i<TABLE_SIZE;i++){
    int s = sineTable[i];
    int u = userTable[i];
    // (256-m)*s + m*u >> 8
    morphTable[i] = (int8_t)((((int32_t)(256 - morph) * s) + ((int32_t)morph * u)) >> 8);
  }
}

static inline int8_t oscSample(Voice* v, int16_t trem){
  v->phase += v->phaseInc;
  uint8_t idx = (uint8_t)(v->phase >> 24); // top 8 bits -> 0..255
  int s = morphTable[idx];
  // tremolo: multiply by (1 + trem/256)
  s = (s * (256 + trem)) >> 8;
  // voice amp
  s = (s * v->amp) >> 8;
  if(s>127) s=127; if(s<-127) s=-127;
  return (int8_t)s;
}

void audio_init(void){
  // Enable master sound
  REG_SOUNDCNT_X = SSTAT_ENABLE;

  // Direct Sound A, 100% volume, both L/R, use Timer0, reset FIFO
  REG_SOUNDCNT_H = SND_OUTPUT_RATIO_100
                 | DSA_OUTPUT_RATIO_100
                 | DSA_OUTPUT_TO_BOTH
                 | DSA_TIMER0
                 | DSA_FIFO_RESET;
  REG_SOUNDCNT_L = 0;

  // Timer0 -> sample rate
  REG_TM0CNT_L = 65536 - (GBA_CLOCK / SAMPLE_RATE);
  REG_TM0CNT_H = TIMER_START | TIMER_IRQ | 0; // prescaler 1

  // Interrupt setup (Timer0 IRQ is attached in main with irqSet)
  // Init voices
  for(int i=0;i<VOICES;i++){
    voices[i].phase=0;
    voices[i].amp=0; // start silent until A is held
    voices[i].phaseInc=hzToPhaseInc(220.0f);
  }
}

void setChordHz(float root){
  // chord semitone offsets
  static const int8_t maj[]  ={0,4,7,12};
  static const int8_t mino[] ={0,3,7,12};
  static const int8_t sus2[] ={0,2,7,12};
  static const int8_t sus4[] ={0,5,7,12};
  static const int8_t dimv[] ={0,3,6,12};
  static const int8_t dom7[] ={0,4,7,10};
  static const int8_t maj7[] ={0,4,7,11};
  const int8_t* off=maj; int n=3;
  switch(chordQuality){
    case 0: off=maj;  n=3; break;
    case 1: off=mino; n=3; break;
    case 2: off=sus2; n=3; break;
    case 3: off=sus4; n=3; break;
    case 4: off=dimv; n=3; break;
    case 5: off=dom7; n=4; break;
    case 6: off=maj7; n=4; break;
  }
  for(int i=0;i<VOICES;i++){
    float semis = (float)(off[i % n] + keySemitone);
    float hz = root * powf(2.0f, semis/12.0f);
    voices[i].phaseInc = hzToPhaseInc(hz);
  }
}

void audio_mix_and_push(void){
  // LFOs
  lfoPhase += 180; // ~0.9 Hz at 32kHz
  float vibf = sinf(2.0f * (float)M_PI * (lfoPhase/65536.0f));
  float tremf= sinf(2.0f * (float)M_PI * ((lfoPhase<<1)/65536.0f));
  int16_t vib  = vibratoOn ? (int16_t)(4.0f * vibf) : 0;        // +/- 4 cents approx
  int16_t trem = tremoloOn ? (int16_t)(64.0f * tremf) : 0;      // amplitude LFO

  // Apply vibrato: tiny modulation to phaseInc
  uint32_t saved[VOICES];
  for(int i=0;i<VOICES;i++){
    saved[i]=voices[i].phaseInc;
    voices[i].phaseInc += (voices[i].phaseInc * vib)/1200; // ~cent-scale
  }

  // Mix all voices
  int mixed=0;
  for(int i=0;i<VOICES;i++) mixed += oscSample(&voices[i], trem);
  if(mixed>127) mixed=127; if(mixed<-127) mixed=-127;

  // Bit-crush sample/hold
  if(crushOn){
    if(++crushHold >= 4){ crushHold=0; crushSample=(int8_t)mixed; }
    mixed = crushSample;
  }

  // Convert to unsigned 8-bit and pack to 32-bit FIFO write
  uint8_t out = (uint8_t)(mixed + 128);
  uint32_t pack = out | (out<<8) | (out<<16) | (out<<24);
  REG_FIFO_A = pack;

  // Restore phaseInc
  for(int i=0;i<VOICES;i++) voices[i].phaseInc = saved[i];
}
