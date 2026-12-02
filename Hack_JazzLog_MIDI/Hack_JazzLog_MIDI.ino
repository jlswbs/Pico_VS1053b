// VS1053 DSP MIDI stream hack - Logistic jazz composer //

/*
  Pot1 = chaos
  Pot2 = samplerate
  Pot3 = none
*/

#include "hardware/structs/rosc.h"
#include "PicoSPI.h"

#define MP3_CLK   2
#define MP3_MOSI  3
#define MP3_MISO  4
#define MP3_CS    5
#define MP3_XDCS  17
#define MP3_DREQ  26
#define MP3_RST   13

#define SCI_MODE          0x00
#define SCI_STATUS        0x01
#define SCI_BASS          0x02
#define SCI_CLOCKF        0x03
#define SCI_DECODE_TIME   0x04
#define SCI_AUDATA        0x05
#define SCI_WRAM          0x06
#define SCI_WRAMADDR      0x07
#define SCI_HDAT0         0x08
#define SCI_HDAT1         0x09
#define SCI_AIADDR        0x0A
#define SCI_VOL           0x0B
#define SCI_AICTRL0       0x0C
#define SCI_AICTRL1       0x0D
#define SCI_AICTRL2       0x0E
#define SCI_AICTRL3       0x0F

#define SM_DIFF           0x00
#define SM_LAYER12        0x01
#define SM_RESET          0x02
#define SM_CANCEL         0x03
#define SM_EARSPEAKER_LO  0x04
#define SM_TESTS          0x05
#define SM_STREAM         0x06
#define SM_EARSPEAKER_HI  0x07
#define SM_DACT           0x08
#define SM_SDIORD         0x09
#define SM_SDISHARE       0x0A
#define SM_SDINEW         0x0B
#define SM_ADPCM          0x0C
#define SM_ADPCM_HP       0x0D
#define SM_LINE1          0x0E
#define SM_CLK_RANGE      0x0F

#define MAXADC    4095
#define MINADC    0

  float r = 0.0f;
  float x = 0.1f;
  uint8_t step = 0;

static inline void seed_random_from_rosc(){
  
  uint32_t random = 0;
  uint32_t random_bit;
  volatile uint32_t *rnd_reg = (uint32_t *)(ROSC_BASE + ROSC_RANDOMBIT_OFFSET);

  for (int k = 0; k < 32; k++) {
    while (1) {
      random_bit = (*rnd_reg) & 1;
      if (random_bit != ((*rnd_reg) & 1)) break;
    }

    random = (random << 1) | random_bit;
  }
  
  srand(random);

}

void WriteReg16(unsigned char address, unsigned int databyte){
  
  while(!digitalRead(MP3_DREQ));
  digitalWrite(MP3_CS, LOW);
  PicoSPI0.transfer(0x02);
  PicoSPI0.transfer(address);
  PicoSPI0.transfer((databyte >> 8) & 0xFF);
  PicoSPI0.transfer(databyte & 0xFF);
  while(!digitalRead(MP3_DREQ));
  digitalWrite(MP3_CS, HIGH);
  
}

void sendByte(uint8_t b) {

  while(!digitalRead(MP3_DREQ)){}
  digitalWrite(MP3_XDCS, LOW);
  PicoSPI0.transfer(b);
  digitalWrite(MP3_XDCS, HIGH);

}

#define WRAM_Y_OFFSET     0x4000
#define MIDI_REVERB_DECAY (WRAM_Y_OFFSET + 0x1E09)
#define MIDI_REVERB_LEVEL (WRAM_Y_OFFSET + 0x1E0A)

void WriteWRAM(uint16_t address, uint16_t value) {
  WriteReg16(SCI_WRAMADDR, address);
  WriteReg16(SCI_WRAM, value);
}

#define SET_MIDI_REVERB(decay, level) do { \
  WriteWRAM(MIDI_REVERB_DECAY, (decay)); \
  WriteWRAM(MIDI_REVERB_LEVEL, (level)); \
} while(0)

unsigned char midi_table[] = {

  // Header chunk (index 0 - 13)
  0x4D,0x54,0x68,0x64,0x00,0x00,0x00,0x06,0x00,0x00,0x00,0x01,0x01,0xE0,
  // Track chunk (index 14 - 21)
  0x4D,0x54,0x72,0x6B,0x00,0x00,0x02,0xC3,
  // Midi events (index 22 - 36)
  0x00,0xFF,0x51,0x03,0x07,0xA1,0x20,
  0x00,0xFF,0x58,0x04,0x04,0x02,0x08,0x08,
  // Initial instrument setup at the start of the track:
  0x00, 0xC0, 0x0D, // Channel 0: Xylophone (0x0D)
  0x00, 0xC1, 0x26, // Channel 1: Synth Bass 1 (0x26)
  0x00, 0xC9, 0x00, // Channel 9 (Drums): Standard Drum Kit (0x00)
  0x00, 0x90        // Start Note On Running Status on Channel 0

};


void setup(){

  seed_random_from_rosc();
  analogReadResolution(12);

  pinMode(MP3_DREQ, INPUT);
  pinMode(MP3_CS, OUTPUT);
  pinMode(MP3_XDCS, OUTPUT);
  pinMode(MP3_RST, OUTPUT);

  PicoSPI0.configure(MP3_CLK, MP3_MOSI, MP3_MISO, MP3_CS, 4000000, 0, true);
  PicoSPI0.transfer(0xFF);

  digitalWrite(MP3_RST, HIGH);
  digitalWrite(MP3_CS, HIGH);
  digitalWrite(MP3_XDCS, HIGH);

  WriteReg16(SCI_CLOCKF, 0x8800); //0x6000
  WriteReg16(SCI_VOL, 0x3F3F);

  SET_MIDI_REVERB(31500, 25000); 

  uint32_t bpm = 60 + (rand() % 291);
  uint32_t mpqn = 60000000 / bpm; 

  midi_table[26] = (mpqn >> 16) & 0xFF;
  midi_table[27] = (mpqn >> 8)  & 0xFF;
  midi_table[28] =  mpqn        & 0xFF;

  unsigned char *p = &midi_table[0];

  while(p <= &midi_table[sizeof(midi_table) - 1]){

    while(!digitalRead(MP3_DREQ)){}
    digitalWrite(MP3_XDCS, LOW);
    PicoSPI0.transfer(*p++);
    digitalWrite(MP3_XDCS, HIGH);

  }

}

void loop(){

  uint16_t srate = map(analogRead(A2), MINADC, MAXADC, 44100, 1000);
  WriteReg16(SCI_AUDATA, srate);

  r = map(analogRead(A1), MINADC, MAXADC, 34999, 39999);
  r /= 10000.0f;
  
  float nx = x;
  x = r * nx * (1.0f - nx);
  uint8_t p = ((uint8_t)(127.0f * x)) & 0x7F;

  sendByte(p);
  step++;

  if (step >= 3) {
    step = 0;
    if (p < 35) {
      sendByte(0x99);
    } else if (p < 85) {
      sendByte(0x90);
    } else {
      sendByte(0x91);
    }
  }

}