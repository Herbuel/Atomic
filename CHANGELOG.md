# Changelog

## 2.0.10

Gates on every trigger, the Optimizer, a poly cable that plays a playhead a channel, and screens that dial the same on every computer. Patches saved with 2.0.7, 2.0.8 or 2.0.9 load and play as they did, with the exceptions under Changed.

### New

**Every trigger output can be lengthened into a gate with the pie beside it.** A small pie on the top right corner of the block of every jack that sends triggers (the top left on the ATN, whose right corner is its clamp's), the SEQ's pulse jack, a step's OUT set to TRG, and a TRG's pulses and ring jacks, sets how long each pulse stands: empty, the 1 ms trigger as before; turned, that share of the step; full, the whole step less a sample, a legato gate that still falls before the next. It stands only where a step is known, under a SEQ that a CLK, a cable in its CLK or one in PHASE drives: a TRG alone, a SEQ alone or picked by hand, and anything no such SEQ walks show no pie and send the 1 ms trigger, a length set before kept for when they are clocked again. It starts empty, so patches play exactly as they did. A drag sets every step of the block alike, as a click on the variant arrows does, and a double-click toggles them between the trigger and a half-step gate; hold Cmd (Ctrl on Windows and Linux) to drag or double-click one step alone. Shift-drag steps it by tenths, and Cmd-Shift-drag one step alone by tenths. The pie is drawn cut out of the panel, so it reads apart from the lamps beside it. The SEQ's gates over a block of TRGs follow the leftmost TRG's pie.

**The TRIG's gate pie on the SEQ.** While a SEQ's OUT reads TRIG over a block of TRGs, the pie its pulses stand by shows on the SEQ too, on the right edge of OUT's block beside its label. It is the leftmost TRG's pie, not a setting of its own: a drag on either moves both, with the same keys, and a patch keeps nothing new.

**Reset on run, in the CLK's menu.** While it is ticked, starting the CLK with RUN is also a reset, the same as a trigger into its reset jack, so every SEQ starts from step one, as a DAW's play does. Untick it and RUN pauses and resumes as before. A new CLK has it ticked; a patch saved with an earlier version opens with it unticked and plays as it did.

**The bracket warns when Smart Rearrangement is off.** While Rack's View > Smart Rearrangement is off, a module dropped into a rig does not push its neighbours aside, so the bracket says so in large bold red where ATOMIC stands: "WARNING: VCV Menu > View > Smart Rearrangement is OFF (recommended ON when using Atomic)". On a rig too short for the sentence, WARNING stays at the left and, after a couple of seconds, the rest scrolls beside it. A hovered part's hint still shows over it, and RESET still answers the pointer.

**The Optimizer, on for every patch.** Atomic Global Settings, at the foot of every Atomic module's menu, holds the Optimizer, which makes the plugin much lighter on the CPU: a slow modulation is worked out in short stretches rather than every sample, a SEQ with nothing due rests until its next step, a rig left alone plays on predicted, and a SEQ playing a saw at audio rate draws its straight stretches by a shortcut; steps, triggers and cables still land on their sample, and your patches sound as they did. It is on in every patch, old ones included; turned off, it stays off for that patch alone and is on again with the next. Keep it on, and turn it off only when debugging or if you suspect it. Above it, Mouse sensitivity sets how fast a drag moves every Atomic screen and pie.

**The CLK's RUN jack takes a trigger as well as a gate (GitHub issue 6).** A gate into RUN runs while it is high, as before; a short trigger toggles run, as a Clocked-style transport sends it. The jack tells which by itself, and its right-click menu can force Gate or Toggle.

### Changed

**A poly cable into a SEQ's drive jack plays one playhead a channel.** A cable of N channels into CLOCK, RESET, PHASE or RATE walks N playheads, each its own lane on the SEQ and its own voices on OUT, up to sixteen; in 2.0.9 it played one. A playhead that arrives with a new channel, or comes back when the cable gains channels again, starts as the one on the channel below it, at the same step and the same place in it, so channels of equal volts play one sequence in step until their own volts move them apart. Each block draws the marks of up to seven playheads, the SEQ's own always first. A patch built that way sounds different, as it now plays what the cable says, and costs more CPU: about four times as much on a rig of fifteen CRVs.

**The screens dial at the same place on every computer.** A drag on a screen (a CLK's tempo, a rate, a step's value) used to count pixels at a pace tuned on a Mac, whose pointer gives very few pixels for a slow hand; a Windows mouse gives several times as many for the same move, so there the screens jumped and could hardly be dialled. Now every screen and pie counts how far the pointer travels on the monitor, whatever the platform and Rack's zoom, at half the old pace, and Mouse sensitivity in Atomic Global Settings speeds it up or slows it down for every Atomic screen at once. Thanks to Omri Cohen, whose livestream showed it.

**The reset jacks are named by what they do.** In BPM a SEQ's reset jack reads RERUN, and its tooltip says whether a trigger restarts at once or arms for the next pulse; the CLK's reads R.ALL where SEQs are in its reach, RESET where none are. In hertz they read SYNC and S.ALL. The jacks themselves are unchanged.

**POLY and MIX say what an earlier gatherer took.** A gatherer's strip says when a POLY to its left already took a SEQ, and a row whose SEQ arpeggiates a POLY says so, so a POLY with fewer channels than expected explains itself.

**The ATN's notes lane snaps to the nearest lit note,** and a press on its handle takes hold of it where it stands rather than jumping.

**A poly cable's playheads are gathered past sixteen voices by MIX,** OUT still stopping at sixteen, and under several playheads the nth records channel n of REC.

**The CLK's RUN mode (Auto, Gate or Toggle) is in the module's own menu,** no longer the jack's, and the menu says PPQ plainly.

**The hints on the bracket are always on.** "Hints on the bracket" is gone from Atomic Help: the bracket always says the keyboard shortcuts of the part under the pointer, and a module standing alone says them in its tooltip. If you had turned them off, they are back.

**The pies are four times faster to drag.** A drag on a rate's pie moves it four times as far as before, and the new gate pie moves at the same pace, so a short drag crosses either's range; the screens keep their speed.

**A variant arrow switches when you let go.** The small arrows that switch a variant, beside the QNT's, ATN's and CLK's titles and beside the jacks of a SEQ and its steps, now act on the release, and only if the pointer stayed where it pressed. A press on one that moves on drags the module, as anywhere else on the panel, so a quick move no longer switches a module's variant by accident.

**A QNT's transpose in semitones moves what a UNI ATN plays.** Over a keyboard transposed in semitones (Transpose by degrees switched off), a UNI ATN kept its floor and top as absolute notes, so the sequence did not move and some of its notes changed to other keys of the moved scale; a transpose by degrees, BI, and no ATN at all moved it. Now the floor and the top are on the keys as set and the transpose moves everything between them, so a sequence from C2 at -3 plays from A1. A patch saved with 2.0.8 or 2.0.9 that has a UNI ATN over a QNT transposed in semitones plays its sequence moved by the transpose.

**A SEQ under PHASE at exactly 10 V plays the same step however the rig was built.** Standing at the top of its turn before a clock's first tick, it played step one when the patch opened and step two once the rig was rebuilt; both now agree.

### Fixed

**The bracket's RESET and NO AUDIO stay lit under the pointer** when the rig's first module is scrolled out of view.

**A TRG refuses a REC take on a ring its IN or a POLY already feeds,** as a CV does.

### Faster

With the Optimizer off too, the engine is lighter: a CLK keeps a beat's frames while nothing moves, the engine's block end is asked once a block rather than every sample, a CRV's arc is worked out with fewer steps and a chained CRV sleeps while its neighbour holds, a SEQ's signal is made in place, a rig with SEQs no longer pays for oversampling's filters it does not use, and a rig that routes nothing or lights nothing new pays nothing for it. The sound is identical. With the Optimizer on, at its defaults, measured on a Mac: slow modulation rigs 1.5 to 6.5 times lighter, sequenced rigs up to 6 times, audio-rate rigs mostly a little lighter (the Super Saw twice), polyphonic ones up to 1.4 times; one rig, the Basic AD Envelope, is a seventh dearer.

### Thanks

To David Beesley (@davidbeesley), for his advice and support throughout, his research into Atomic's speed, and the optimization patches this release carries: the exact engine work under Faster and the saw's straight-line shortcut behind the Optimizer, with his own red team of them. To ryanyard (GitHub) for issue 6 (a RUN jack fed by a pulsing clock) and guidog (GitHub) for explaining it and checking the docs. To Omri Cohen (YouTube), whose livestream found the screens too fast to dial on his machine and asked the POLY question the panel now answers. To cubistguitar, DaveVenom, purf and alainherbuel (forum) for the gates, and twatmunro (YouTube), nugglix and ScreenSlave (forum) for pushing on CPU. To nugglix (forum), who asked for the manual's sources, now open to pull requests in docs/.

## 2.0.9

A quiet release: a lighter SEQ and two small changes. Patches saved with 2.0.7 or 2.0.8 load and play as they did, with the exceptions under Changed.

### Changed

**EOC in reverse.** A SEQ walking backwards now fires its EOC when it wraps from step one round to the last step, and no longer when it arrives on step one. If a patch used the old start-of-cycle pulse to trigger something in reverse, that pulse has moved to the wrap.

**The swap menu opens on Cmd alone** (Ctrl on Windows and Linux). Alt is left to Rack, whose Alt-click pans the rack, and Cmd-D duplicates as it does in Rack.

### Faster

The SEQ's walk skips work it can prove has no effect, and a step with one voice no longer pays for the code that sounds several. A rig of SEQs costs about what it did in 2.0.7, with 2.0.8's features. The sound is identical.

## 2.0.8

Mostly ideas from the forum thread and the YouTube comments: steps that jump and fire, the SEQ's pulse jack by choice, a bigger MIX, a POLY you can plug into and pull from row by row, a unipolar ATN, and a long list of fixes. Patches saved with 2.0.7 load and play as they did.

### New

**Steps that jump and fire.** Every step a SEQ walks, a CV, CRV, TRG, QNT or ATN, has two small arrows beside each of its jacks. IN is SET (as before) or JUMP: a trigger sends the SEQ's playhead to that step on its next clock, at once if no clock runs. OUT is OUT (the step's value, as before) or TRG: a trigger as a playhead lands on the step. A plain click on the arrows sets the whole block, Cmd-click (Ctrl on Windows and Linux) just that step. A jump fed by a step's own trigger takes the place of that step, as on most hardware sequencers, so a cable from step 8's OUT to step 3's IN loops steps 3 to 7. A TRG the walk never leaves fires its trigger once a cycle. With a poly cable, channel n jumps or fires for playhead n. Left on their defaults, the variants cost no CPU.

**The SEQ's pulse jack, EOC, STEP or TIE.** The jack over OUT is now set by its arrows: EOC once a cycle, STEP on every step, or TIE, a trigger only when the step changes to another voltage, so an envelope fires only on a new note. Before, only a cable in PHASE turned it to STEP; a 2.0.7 patch with PHASE cabled loads at STEP, as it played.

**The TRG has one mode for pulses or gates.** The leftmost TRG of a SEQ's block sets the whole block to pulses or held gates from its corner, and the SEQ's OUT reads as a gate while its block holds gates. A SEQ walking a TRG whose steps a cable sets decides each hit exactly, so one SEQ's gates can set another's pattern with no ghost or lost hit.

**The MIX grows to 64 channels**, from bonded sources, a poly cable, or as many stacked cables as rows; past fifteen the rows share the same height. A MIX saved on 15 or 32 rows loads onto its 64.

**The POLY's rows are jacks.** Hold Cmd (Ctrl) over a POLY to reveal each row's jack and drag a single channel out of it, mono. A cable carried over a row with a channel lands on the jack it needs, and a row's own input replaces that channel. A cabled row's plug shows without Cmd and unplugs with a plain drag; the bar either side switches the row, and a row left out shows a faint line.

**A unipolar ATN.** The title's arrows switch the ATN between BI and UNI, where the window runs from the offset to the gain. Over a keyboard, + sets the floor note and x the top, say a root at C3 and a sequence that never goes below it.

**Free rate both ways.** The rate pie now goes below x1 too, down to /1.99, counter-clockwise.

**Atomic Help** in every module's right-click menu links to that module's page of the manual and to the tutorial at its chapter.

### Changed

A SEQ in ONCE no longer previews a member held under the mouse; only PREVIEW does. Randomize now rolls what a rig plays and never what it is made of, on the ATN, CRV, POLY, MIX and SEQ.

### Fixed

SEQ: a SEQ ringing on a still jack, and a false edge at a SEQ's start under a turn; EOC fires every cycle where a step's IN is cabled, and no EOC fires when the clock is pulled on step one; a block reshaped while it plays (members added or removed, a direction turned, a rate changed, under PHASE or in ONCE) keeps its step and strikes no stray trigger; a STEP typed while driven jumps there; a slew time typed is one undo, and "0.2 s" reads as seconds.

CLK: in hertz, the readout and the pitch follow the mean of the cable's gaps and a pitch that moved in the last second; the HZ screen's double click honours the V/OCT gain; a PPQN chosen while paused pulses at once after RUN.

QNT: a quantized chain left a semitone short; a CV under QNT ATN takes the note nearest the pitch before the offset moves it.

ATN: a poly cable in the gain or offset jack is honoured channel by channel in every job; a boosted gain is held at x1 over notes, and a gain stroke begun boosted stops at x10; a lit ATN walked by a SEQ previews under the hand; ATNs in a long row settle before the first sound.

CV and CRV: a NaN or infinity into IN reads as 0 V rather than +10 V; a REC take is placed exactly; a pulled cable shows what it left from the first frame; a CRV chain's curve stays drawn when its last screen scrolls out of view; a CRV point's field takes no typed value where it takes no drag; a RIG scene keeps a CRV start that its IN holds.

TRG: rings added under a held gate fire nothing, and a ring blooms as it fires whatever lit it.

POLY and MIX: a recoloured IN cable reaches the CVs a POLY feeds at once; a POLY or MIX pulled out of its rig drops its source menu at once and gets it back when bonded again; a quick second Shift or Cmd click on a MIX row keeps its level.

RIG: scenes saved by 2.0.7 recall as they did; a duplicated or pasted RIG finds its own modules; undo keeps the scenes whole, and the note's undo is its own; with SCENE patched a bank change is heard at once; the patch's rig path on Windows.

GAP: a GAP made from a patch, a rig or a paste opens faded.

## 2.0.7

Steadier on Windows, a little lighter on the CPU, and fixes for the RIG's file paths and the quantizer.

## 2.0.5

No crash or freeze when loading rigs with several engine threads, and lower CPU.

## 2.0.4

The fourth beta. A bracket drag keeps sequencers in step, and modules join only when both sides agree. The MIX's hints fit their tooltip, and eight factory rigs have their pendulum and oversampling settings corrected.

## 2.0.0

The first public release of Atomic: SEQ, CLK, QNT, CV, CRV, ATN, TRG, POLY, MIX, RIG and GAP.
