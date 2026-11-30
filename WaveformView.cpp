#include "WaveformView.h"

#include <cstring>


WaveformView::WaveformView(BRect frame)
	:
	BView(frame, "waveform", B_FOLLOW_ALL, B_WILL_DRAW),
	fRecorder(NULL)
{
	memset(fSamples, 0, sizeof(fSamples));
	SetViewColor(16, 16, 16);
}


WaveformView::~WaveformView()
{
}


void
WaveformView::SetRecorder(WavRecorder* recorder)
{
	fRecorder = recorder;
}


void
WaveformView::Draw(BRect updateRect)
{
	BRect bounds = Bounds();

	SetHighColor(16, 16, 16);
	FillRect(bounds);

	SetHighColor(48, 48, 48);
	float midY = bounds.Height() / 2.0f;
	StrokeLine(BPoint(bounds.left, midY), BPoint(bounds.right, midY));

	if (fRecorder == NULL || !fRecorder->IsRecording())
		return;

	fRecorder->CopyScopeBuffer(fSamples);

	SetHighColor(80, 220, 120);
	float scaleY = midY / 32768.0f;
	float stepX = bounds.Width() / (float)(WavRecorder::kScopeSamples - 1);

	BPoint previous(bounds.left, midY - fSamples[0] * scaleY);
	for (int32 i = 1; i < WavRecorder::kScopeSamples; i++) {
		BPoint point(bounds.left + i * stepX, midY - fSamples[i] * scaleY);
		StrokeLine(previous, point);
		previous = point;
	}
}
