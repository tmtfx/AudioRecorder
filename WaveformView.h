#ifndef WAVEFORM_VIEW_H
#define WAVEFORM_VIEW_H

#include <View.h>

#include "WavRecorder.h"


class WaveformView : public BView {
public:
								WaveformView(BRect frame);
	virtual						~WaveformView();

	virtual	void				Draw(BRect updateRect);

			void				SetRecorder(WavRecorder* recorder);

private:
			WavRecorder*		fRecorder;
			int16				fSamples[WavRecorder::kScopeSamples];
};

#endif
