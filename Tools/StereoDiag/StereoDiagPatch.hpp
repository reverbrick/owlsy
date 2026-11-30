#ifndef __StereoDiagPatch_hpp__
#define __StereoDiagPatch_hpp__

/*
 * Stereo I/O diagnostic patch for OpenWare/Owlsy.
 *
 * Mode = Parameter A (CC 20), mode m selected by CC value m*16+8:
 *   0  mute (default)                       CC20 = 08
 *   1  L: 440 Hz      R: silence            CC20 = 18
 *   2  L: silence     R: 440 Hz             CC20 = 28
 *   3  L: 440 Hz      R: 660 Hz             CC20 = 38
 *   4  passthrough    inL->outL, inR->outR  CC20 = 48
 *   5  swap           inL->outR, inR->outL  CC20 = 58
 *   6  passthrough, R attenuated by 12 dB   CC20 = 68
 *   7  1 kHz on both channels at level set by Parameter B (CC 21):
 *      level dBFS = -60 + 60 * B  (CC21 = 127 -> about 0 dBFS)   CC20 = 78
 * Test tones in modes 1-3 are at -20 dBFS.
 *
 * Every ~0.5 s the debug message (read with CC 67 = 0x22) reports
 *   "m<mode> in <L> <R> out <L> <R> clip <L> <R>"
 * where levels are the peak over the window in tenths of dBFS (-999 = silence)
 * and clip counts are cumulative input samples with |x| >= 0.999 (since mode change).
 */
#include "Patch.h"
#include "SineOscillator.h"

class StereoDiagPatch : public Patch {
private:
  SineOscillator oscL, oscR;
  int mode = -1;
  float peakInL = 0, peakInR = 0, peakOutL = 0, peakOutR = 0;
  int clipL = 0, clipR = 0;
  int samples = 0;
  static int tenthsDb(float peak){
    if(peak < 1e-5f) return -999;
    return (int)(200.0f * log10f(peak));
  }
  static float peakOf(FloatArray a){
    float lo = a.getMinValue(), hi = a.getMaxValue();
    return hi > -lo ? hi : -lo;
  }
public:
  StereoDiagPatch() {
    registerParameter(PARAMETER_A, "Mode");
    registerParameter(PARAMETER_B, "Level");
    oscL.setSampleRate(getSampleRate());
    oscR.setSampleRate(getSampleRate());
  }
  void processAudio(AudioBuffer &buffer) {
    FloatArray left = buffer.getSamples(LEFT_CHANNEL);
    FloatArray right = buffer.getSamples(RIGHT_CHANNEL);
    int size = buffer.getSize();
    int m = (int)(getParameterValue(PARAMETER_A) * 8);
    if(m > 7) m = 7;
    if(m != mode){ mode = m; clipL = clipR = 0; }
    // input metering
    float pl = peakOf(left), pr = peakOf(right);
    if(pl > peakInL) peakInL = pl;
    if(pr > peakInR) peakInR = pr;
    for(int i = 0; i < size; i++){
      if(left[i] >= 0.999f || left[i] <= -0.999f) clipL++;
      if(right[i] >= 0.999f || right[i] <= -0.999f) clipR++;
    }
    const float tone = 0.1f; // -20 dBFS
    switch(mode){
    case 1:
      oscL.setFrequency(440); oscL.generate(left); left.multiply(tone); right.clear();
      break;
    case 2:
      oscR.setFrequency(440); oscR.generate(right); right.multiply(tone); left.clear();
      break;
    case 3:
      oscL.setFrequency(440); oscL.generate(left); left.multiply(tone);
      oscR.setFrequency(660); oscR.generate(right); right.multiply(tone);
      break;
    case 4:
      break; // in-place passthrough
    case 5:
      for(int i = 0; i < size; i++){ float t = left[i]; left[i] = right[i]; right[i] = t; }
      break;
    case 6:
      right.multiply(0.25f); // -12 dB
      break;
    case 7: {
      float level = powf(10.0f, (-60.0f + 60.0f * getParameterValue(PARAMETER_B)) / 20.0f);
      oscL.setFrequency(1000); oscL.generate(left); left.multiply(level); right.copyFrom(left);
      break;
    }
    default:
      left.clear(); right.clear();
      break;
    }
    pl = peakOf(left); pr = peakOf(right);
    if(pl > peakOutL) peakOutL = pl;
    if(pr > peakOutR) peakOutR = pr;
    samples += size;
    if(samples >= getSampleRate() / 2){
      char buf[64];
      char* p = buf;
      p = stpcpy(p, "m");
      p = stpcpy(p, msg_itoa(mode, 10));
      p = stpcpy(p, " in ");
      p = stpcpy(p, msg_itoa(tenthsDb(peakInL), 10));
      p = stpcpy(p, " ");
      p = stpcpy(p, msg_itoa(tenthsDb(peakInR), 10));
      p = stpcpy(p, " out ");
      p = stpcpy(p, msg_itoa(tenthsDb(peakOutL), 10));
      p = stpcpy(p, " ");
      p = stpcpy(p, msg_itoa(tenthsDb(peakOutR), 10));
      p = stpcpy(p, " clip ");
      p = stpcpy(p, msg_itoa(clipL, 10));
      p = stpcpy(p, " ");
      p = stpcpy(p, msg_itoa(clipR, 10));
      debugMessage(buf);
      peakInL = peakInR = peakOutL = peakOutR = 0;
      samples = 0;
    }
  }
};

#endif // __StereoDiagPatch_hpp__
