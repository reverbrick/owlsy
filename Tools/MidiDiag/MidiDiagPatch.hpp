#ifndef __MidiDiagPatch_hpp__
#define __MidiDiagPatch_hpp__

/*
 * MIDI delivery diagnostic patch for OpenWare/Owlsy.
 *
 * Counts notes arriving through both firmware delivery paths:
 *  - processMidi()   : registered SYSTEM_FUNCTION_MIDI callback (MidiReceiver::receive())
 *  - buttonChanged() : legacy note->button path (MidiHandler::handleNoteOn/Off,
 *                      bid = MIDI_NOTE_BUTTON (0x80) + note; called from USB IRQ context)
 * and reports the counters as the program debug message (read with CC 67 = 0x22,
 * e.g. `midiprobe -d OWL- send B0 43 22`). The message is only rebuilt at most twice
 * per second and only when something changed.
 *
 * Audio: sine at the last note's pitch while any note is held (from either path).
 * Notes 60..71 sound on BOTH channels, so the result does not depend on which output
 * is monitored; notes < 60 sound on LEFT only and notes >= 72 on RIGHT only, to identify
 * which codec channel a given output jack / mono cable carries.
 */
#include "Patch.h"
#include "SineOscillator.h"

#define DIAG_MIDI_NOTE_BUTTON 0x80 /* OpenWare Source/OpenWareMidiControl.h MIDI_NOTE_BUTTON */

class MidiDiagPatch : public Patch {
private:
  SineOscillator osc;
  volatile int midiOn = 0, midiOff = 0, midiOther = 0;
  volatile int btnOn = 0, btnOff = 0;
  volatile int lastNote = 69, lastVel = 0;
  volatile int held = 0;
  int reported = -1;
  int samplesSinceReport = 0;
  static float noteToFrequency(float note){
    return 440 * exp2f((note - 69) / 12);
  }
public:
  MidiDiagPatch() {
    osc.setSampleRate(getSampleRate());
    debugMessage("diag ready");
  }
  void processMidi(MidiMessage msg){
    if(msg.isNoteOn()){
      midiOn++; lastNote = msg.getNote(); lastVel = msg.getVelocity(); held = 1;
    }else if(msg.isNoteOff()){
      midiOff++; held = 0;
    }else{
      midiOther++;
    }
  }
  void buttonChanged(PatchButtonId bid, uint16_t value, uint16_t samples){
    if(bid >= DIAG_MIDI_NOTE_BUTTON){
      if(value){ btnOn++; lastNote = bid - DIAG_MIDI_NOTE_BUTTON; held = 1; }
      else { btnOff++; held = 0; }
    }
  }
  void processAudio(AudioBuffer &buffer) {
    FloatArray left = buffer.getSamples(LEFT_CHANNEL);
    FloatArray right = buffer.getSamples(RIGHT_CHANNEL);
    osc.setFrequency(noteToFrequency(lastNote));
    osc.generate(left);
    left.multiply(held ? 0.5f : 0.0f);
    right.copyFrom(left);
    // Channel identification: notes < 60 sound on LEFT only, notes >= 72 on RIGHT only
    if(lastNote < 60)
      right.clear();
    else if(lastNote >= 72)
      left.clear();
    samplesSinceReport += buffer.getSize();
    int sum = midiOn + midiOff + midiOther + btnOn + btnOff;
    if(sum != reported && samplesSinceReport > getSampleRate() / 2){
      // cb = processMidi callback on/off/other, bt = note-button on/off
      debugMessage("cb/bt", (midiOn * 100 + midiOff) * 100 + midiOther, btnOn * 100 + btnOff, lastNote);
      reported = sum;
      samplesSinceReport = 0;
    }
  }
};

#endif // __MidiDiagPatch_hpp__
