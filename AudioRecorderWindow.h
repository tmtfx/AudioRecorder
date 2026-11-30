#ifndef AUDIO_RECORDER_WINDOW_H
#define AUDIO_RECORDER_WINDOW_H

#include <Window.h>

#include <vector>

#include "TonePlayer.h"
#include "WavRecorder.h"

class BButton;
class BFilePanel;
class BMenuField;
class BMessageRunner;
class BPopUpMenu;
class BStringView;
class BTextControl;
class WaveformView;


class AudioRecorderWindow : public BWindow {
public:
								AudioRecorderWindow();
	virtual						~AudioRecorderWindow();

	virtual	void				MessageReceived(BMessage* message);
	virtual	bool				QuitRequested();

private:
			void				_RefreshDevices();
			void				_ToggleRecording();
			void				_StartRecording();
			void				_StopRecording();
			void				_UpdateStatus();
			void				_ToggleTone();

			std::vector<audio_input_info>	fInputs;

			BPopUpMenu*			fDeviceMenu;
			BMenuField*			fDeviceField;
			BTextControl*		fPathControl;
			BButton*			fChooseButton;
			BTextControl*		fRateControl;
			BTextControl*		fChannelsControl;
			BButton*			fRecordButton;
			BButton*			fToneButton;
			BStringView*		fStatusView;
			WaveformView*		fWaveView;

			BFilePanel*			fSavePanel;
			BMessageRunner*		fStatusRunner;

			WavRecorder			fRecorder;
			TonePlayer			fTonePlayer;
};

#endif
