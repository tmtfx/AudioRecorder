#include "TonePlayer.h"

#include <ByteOrder.h>
#include <SoundPlayer.h>

#include <cmath>
#include <cstring>


static const double kTwoPi = 6.283185307179586;


TonePlayer::TonePlayer()
	:
	fPlayer(NULL),
	fPhase(0.0),
	fFrequency(1000.0f),
	fAmplitude(0.25f)
{
}


TonePlayer::~TonePlayer()
{
	Stop();
}


status_t
TonePlayer::Start(float frequency, float amplitude)
{
	if (fPlayer != NULL)
		return B_BUSY;

	fFrequency = frequency;
	fAmplitude = amplitude;
	fPhase = 0.0;

	fPlayer = new BSoundPlayer("AudioRecorder test tone", _FillBuffer, NULL,
		this);
	status_t status = fPlayer->InitCheck();
	if (status != B_OK) {
		delete fPlayer;
		fPlayer = NULL;
		return status;
	}

	status = fPlayer->Start();
	if (status != B_OK) {
		delete fPlayer;
		fPlayer = NULL;
		return status;
	}

	fPlayer->SetHasData(true);
	return B_OK;
}


void
TonePlayer::Stop()
{
	if (fPlayer == NULL)
		return;

	fPlayer->Stop();
	delete fPlayer;
	fPlayer = NULL;
}


void
TonePlayer::_FillBuffer(void* cookie, void* buffer, size_t size,
	const media_raw_audio_format& format)
{
	((TonePlayer*)cookie)->_Fill(buffer, size, format);
}


void
TonePlayer::_Fill(void* buffer, size_t size, const media_raw_audio_format& format)
{
	int32 bytesPerSample = format.format
		& media_raw_audio_format::B_AUDIO_SIZE_MASK;
	int32 channels = format.channel_count;
	int32 frameSize = bytesPerSample * channels;
	if (frameSize <= 0 || channels <= 0) {
		memset(buffer, 0, size);
		return;
	}

	int32 frameCount = (int32)(size / frameSize);
	double step = fFrequency / format.frame_rate;
	bool swap = format.byte_order != B_MEDIA_HOST_ENDIAN;

	uint8* out = (uint8*)buffer;
	for (int32 i = 0; i < frameCount; i++) {
		float sample = (float)(sin(fPhase * kTwoPi) * fAmplitude);
		fPhase += step;
		if (fPhase >= 1.0)
			fPhase -= 1.0;

		for (int32 c = 0; c < channels; c++) {
			uint8* dest = out + (off_t)i * frameSize + c * bytesPerSample;

			if (format.format == media_raw_audio_format::B_AUDIO_FLOAT) {
				float v = sample;
				if (swap)
					v = B_SWAP_FLOAT(v);
				memcpy(dest, &v, sizeof(float));
			} else if (format.format == media_raw_audio_format::B_AUDIO_SHORT) {
				int16 v = (int16)(sample * 32767.0f);
				if (swap)
					v = (int16)B_SWAP_INT16((uint16)v);
				memcpy(dest, &v, sizeof(int16));
			} else if (format.format == media_raw_audio_format::B_AUDIO_INT) {
				int32 v = (int32)(sample * 2147483647.0f);
				if (swap)
					v = (int32)B_SWAP_INT32((uint32)v);
				memcpy(dest, &v, sizeof(int32));
			} else if (format.format == media_raw_audio_format::B_AUDIO_UCHAR) {
				dest[0] = (uint8)(128 + sample * 127.0f);
			} else {
				memset(dest, 0, bytesPerSample);
			}
		}
	}
}
