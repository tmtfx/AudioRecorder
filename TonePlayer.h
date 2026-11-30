#ifndef TONE_PLAYER_H
#define TONE_PLAYER_H

#include <MediaDefs.h>

class BSoundPlayer;


// Generates a continuous sine tone through the default system audio output.
// Meant for a loopback test: cable the line/headphone out into the line-in
// or mic-in jack, play the tone, and record with WavRecorder at the same
// time -- if the tone shows up in the capture, the whole chain (driver +
// Media Kit + this app) works end to end, independent of whether anything
// else is plugged into the input.
class TonePlayer {
public:
								TonePlayer();
								~TonePlayer();

			status_t			Start(float frequency = 1000.0f,
									float amplitude = 0.25f);
			void				Stop();

			bool				IsPlaying() const { return fPlayer != NULL; }

private:
	static	void				_FillBuffer(void* cookie, void* buffer,
									size_t size,
									const media_raw_audio_format& format);
			void				_Fill(void* buffer, size_t size,
									const media_raw_audio_format& format);

			BSoundPlayer*		fPlayer;
			double				fPhase;
			float				fFrequency;
			float				fAmplitude;
};

#endif
