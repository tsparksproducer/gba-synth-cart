#include <gba.h>
#include <stdio.h>
#include "synth.h"

static uint8_t cursor=0; // editing which control point
static const char* chordNames[] = {"Maj","Min","Sus2","Sus4","Dim","7","Maj7"};

void on_timer0(){
  audio_mix_and_push();
  REG_IF = IRQ_TIMER0;
}

static void drawUI(){
  iprintf("\x1b[2J"); // clear
  iprintf(" GBA Chiptune Synth\n");
  iprintf(" A: Play  B: Morph  L/R: Key %+d\n", (int)keySemitone);
  iprintf(" SELECT: Chord %s  START: FX vib/trem/crush\n", chordNames[chordQuality]);
  iprintf(" D-Pad: Edit wave point %02d (Y=%d)\n\n", cursor, pointsY[cursor]);

  // crude waveform bargraph (32 samples preview)
  for(int i=0;i<32;i++){
    int idx = (i * TABLE_SIZE)/32;
    int v = morphTable[idx]; // -127..127
    int col = (v + 128)/16;  // 0..16
    iprintf("%02X |", idx);
    for(int j=0;j<16;j++){
      if(j==col) iprintf("*");
      else iprintf(".");
    }
    iprintf("|\n");
  }
}

int main(void){
  irqInit();
  irqSet(IRQ_TIMER0, on_timer0);
  irqEnable(IRQ_VBLANK | IRQ_TIMER0);

  consoleDemoInit();
  iprintf("\n Booting...\n");

  initTables();
  rebuildUserFromPoints();
  rebuildMorph();
  audio_init();
  setChordHz(440.0f); // A4

  drawUI();

  while(1){
    VBlankIntrWait();
    scanKeys();
    u16 kd = keysDown();
    u16 kh = keysHeld();
    bool uiDirty=false;

    // Play/sustain
    if(kd & KEY_A){ for(int i=0;i<VOICES;i++) voices[i].amp=220; uiDirty=true; }
    if(!(kh & KEY_A)){ for(int i=0;i<VOICES;i++) voices[i].amp=0; uiDirty=true; }

    // Key change
    if(kd & KEY_L){ keySemitone--; setChordHz(440.0f); uiDirty=true; }
    if(kd & KEY_R){ keySemitone++; setChordHz(440.0f); uiDirty=true; }

    // Chord quality
    if(kd & KEY_SELECT){ chordQuality=(chordQuality+1)%7; setChordHz(440.0f); uiDirty=true; }

    // Morph cycle 0 -> 128 -> 255
    if(kd & KEY_B){
      morph = (morph==0)?128: (morph==128?255:0);
      rebuildMorph(); uiDirty=true;
    }

    // FX toggle sequence and bitcrush toggle
    if(kd & KEY_START){
      if(!vibratoOn){ vibratoOn=1; tremoloOn=1; }
      else if(tremoloOn){ tremoloOn=0; }
      else { vibratoOn=0; }
      crushOn ^= 1;
      uiDirty=true;
    }

    // Wave edit
    if(kd & KEY_RIGHT && cursor<15){ cursor++; uiDirty=true; }
    if(kd & KEY_LEFT  && cursor>0 ){ cursor--; uiDirty=true; }
    if(kh & KEY_UP   ){ if(pointsY[cursor]<127) pointsY[cursor]++; uiDirty=true; }
    if(kh & KEY_DOWN ){ if(pointsY[cursor]>-127) pointsY[cursor]--; uiDirty=true; }
    if(uiDirty){ rebuildUserFromPoints(); rebuildMorph(); drawUI(); }
  }
}
