#include "AudioRecorderWindow.h"

#include <Alert.h>
#include <Application.h>
#include <Button.h>
#include <FilePanel.h>
#include <LayoutBuilder.h>
#include <MediaRoster.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <Message.h>
#include <MessageRunner.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <StringView.h>
#include <TextControl.h>

#include "WaveformView.h"

#include <cstdlib>
#include <cstring>


enum {
	kMsgRefreshDevices	= 'rdev',
	kMsgChoosePath		= 'cpth',
	kMsgPathChosen		= 'pchs',
	kMsgToggleRecord	= 'trec',
	kMsgUpdateStatus	= 'ustt',
	kMsgOpenMixer		= 'mixr',
	kMsgToggleTone		= 'ttne'
};


AudioRecorderWindow::AudioRecorderWindow()
	:
	BWindow(BRect(100, 100, 580, 520), "Audio Recorder", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS),
	fDeviceMenu(NULL),
	fSavePanel(NULL),
	fStatusRunner(NULL)
{
	fDeviceMenu = new BPopUpMenu("devices");
	fDeviceField = new BMenuField("deviceField", "Input device:", fDeviceMenu);

	BButton* refreshButton = new BButton("refresh", "Refresh",
		new BMessage(kMsgRefreshDevices));

	// Opens the device's own native mixer/control panel (gain, mute, input
	// select...) so levels can be checked and raised without leaving this
	// tool -- see BMediaRoster::StartControlPanel().
	BButton* mixerButton = new BButton("mixer", "Mixer" B_UTF8_ELLIPSIS,
		new BMessage(kMsgOpenMixer));

	fPathControl = new BTextControl("path", "Output WAV file:",
		"/boot/home/audio_test.wav", NULL);

	fChooseButton = new BButton("choose", "Choose" B_UTF8_ELLIPSIS,
		new BMessage(kMsgChoosePath));

	fRateControl = new BTextControl("rate", "Sample rate (0 = auto):", "0",
		NULL);
	fChannelsControl = new BTextControl("channels", "Channels (0 = auto):",
		"0", NULL);

	fRecordButton = new BButton("record", "Start Recording",
		new BMessage(kMsgToggleRecord));

	// Loopback test helper: cable line/headphone-out into line/mic-in, play
	// the tone, and record at the same time. See TonePlayer.h.
	fToneButton = new BButton("tone", "Play Test Tone",
		new BMessage(kMsgToggleTone));

	fStatusView = new BStringView("status", "Idle.");

	fWaveView = new WaveformView(BRect(0, 0, 0, 0));
	fWaveView->SetRecorder(&fRecorder);
	fWaveView->SetExplicitMinSize(BSize(300, 140));

	BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
		.SetInsets(B_USE_WINDOW_SPACING)
		.AddGroup(B_HORIZONTAL)
			.Add(fDeviceField)
			.Add(refreshButton)
			.Add(mixerButton)
			.AddGlue()
		.End()
		.AddGroup(B_HORIZONTAL)
			.Add(fPathControl)
			.Add(fChooseButton)
		.End()
		.AddGroup(B_HORIZONTAL)
			.Add(fRateControl)
			.Add(fChannelsControl)
			.AddGlue()
		.End()
		.Add(fWaveView)
		.AddGroup(B_HORIZONTAL)
			.Add(fStatusView)
			.AddGlue()
			.Add(fToneButton)
			.Add(fRecordButton)
		.End();

	_RefreshDevices();
}


AudioRecorderWindow::~AudioRecorderWindow()
{
	delete fStatusRunner;
	delete fSavePanel;
}


void
AudioRecorderWindow::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgRefreshDevices:
			_RefreshDevices();
			break;

		case kMsgChoosePath:
		{
			if (fSavePanel == NULL) {
				BMessenger target(this);
				fSavePanel = new BFilePanel(B_SAVE_PANEL, &target, NULL, 0,
					false, new BMessage(kMsgPathChosen));
			}
			fSavePanel->Show();
			break;
		}

		case kMsgPathChosen:
		{
			entry_ref dirRef;
			BString name;
			if (message->FindRef("directory", &dirRef) == B_OK
				&& message->FindString("name", &name) == B_OK) {
				BPath path(&dirRef);
				path.Append(name.String());
				fPathControl->SetText(path.Path());
			}
			break;
		}

		case kMsgToggleRecord:
			_ToggleRecording();
			break;

		case kMsgToggleTone:
			_ToggleTone();
			break;

		case kMsgOpenMixer:
		{
			int32 index = fDeviceMenu->IndexOf(fDeviceMenu->FindMarked());
			if (index < 0 || (size_t)index >= fInputs.size()) {
				(new BAlert("Error", "No input device selected.", "OK"))
					->Go();
				break;
			}

			status_t status = BMediaRoster::Roster()->StartControlPanel(
				fInputs[index].node);
			if (status != B_OK) {
				BString text;
				text << "Could not open this device's control panel: "
					<< strerror(status)
					<< "\n\nTry Haiku's Media preferences instead, and "
						"check the recording gain / input boost there.";
				(new BAlert("Error", text.String(), "OK"))->Go();
			}
			break;
		}

		case kMsgUpdateStatus:
			_UpdateStatus();
			break;

		default:
			BWindow::MessageReceived(message);
			break;
	}
}


bool
AudioRecorderWindow::QuitRequested()
{
	if (fRecorder.IsRecording())
		_StopRecording();
	fTonePlayer.Stop();

	be_app->PostMessage(B_QUIT_REQUESTED);
	return true;
}


void
AudioRecorderWindow::_RefreshDevices()
{
	if (fRecorder.IsRecording())
		return;

	while (fDeviceMenu->CountItems() > 0)
		delete fDeviceMenu->RemoveItem((int32)0);

	WavRecorder::ListInputs(fInputs);

	for (size_t i = 0; i < fInputs.size(); i++) {
		BString label = fInputs[i].name;
		if (fInputs[i].is_default)
			label << " (default)";

		BMenuItem* item = new BMenuItem(label.String(), NULL);
		fDeviceMenu->AddItem(item);

		if (fInputs[i].is_default)
			item->SetMarked(true);
	}

	if (fDeviceMenu->FindMarked() == NULL && fDeviceMenu->CountItems() > 0)
		static_cast<BMenuItem*>(fDeviceMenu->ItemAt(0))->SetMarked(true);
}


void
AudioRecorderWindow::_ToggleRecording()
{
	if (fRecorder.IsRecording())
		_StopRecording();
	else
		_StartRecording();
}


void
AudioRecorderWindow::_StartRecording()
{
	int32 index = fDeviceMenu->IndexOf(fDeviceMenu->FindMarked());
	if (index < 0 || (size_t)index >= fInputs.size()) {
		(new BAlert("Error", "No input device selected.", "OK"))->Go();
		return;
	}

	// 0 (or a blank/negative field) means "auto": let WavRecorder leave
	// that part of the format wildcarded so it negotiates whatever the
	// device's driver actually supports natively.
	float rate = atof(fRateControl->Text());
	int32 channels = atol(fChannelsControl->Text());
	if (rate < 0)
		rate = 0;
	if (channels < 0)
		channels = 0;

	status_t status = fRecorder.Start(fInputs[index].node,
		fPathControl->Text(), rate, channels);

	if (status != B_OK) {
		BString text;
		text << "Could not start recording: " << strerror(status);
		(new BAlert("Error", text.String(), "OK"))->Go();
		return;
	}

	fRecordButton->SetLabel("Stop Recording");
	fDeviceField->SetEnabled(false);
	fPathControl->SetEnabled(false);
	fChooseButton->SetEnabled(false);
	fRateControl->SetEnabled(false);
	fChannelsControl->SetEnabled(false);

	delete fStatusRunner;
	BMessage update(kMsgUpdateStatus);
	fStatusRunner = new BMessageRunner(BMessenger(this), &update, 100000);

	_UpdateStatus();
}


void
AudioRecorderWindow::_StopRecording()
{
	fRecorder.Stop();

	delete fStatusRunner;
	fStatusRunner = NULL;

	fRecordButton->SetLabel("Start Recording");
	fDeviceField->SetEnabled(true);
	fPathControl->SetEnabled(true);
	fChooseButton->SetEnabled(true);
	fRateControl->SetEnabled(true);
	fChannelsControl->SetEnabled(true);

	fStatusView->SetText("Idle.");
	fWaveView->Invalidate();
}


void
AudioRecorderWindow::_UpdateStatus()
{
	if (!fRecorder.IsRecording())
		return;

	bigtime_t elapsed = system_time() - fRecorder.StartTime();
	int32 seconds = (int32)(elapsed / 1000000);
	off_t bytes = fRecorder.BytesRecorded();
	float peak = fRecorder.PeakLevel();

	BString text;
	text.SetToFormat("Recording...  %02" B_PRId32 ":%02" B_PRId32 "   %.1f KB   ",
		seconds / 60, seconds % 60, bytes / 1024.0);
	if (peak <= -999.0f)
		text << "Peak: -inf dB (silenzio)";
	else {
		BString peakText;
		peakText.SetToFormat("Peak: %.1f dB", peak);
		text << peakText;
	}
	fStatusView->SetText(text.String());

	fWaveView->Invalidate();
}


void
AudioRecorderWindow::_ToggleTone()
{
	if (fTonePlayer.IsPlaying()) {
		fTonePlayer.Stop();
		fToneButton->SetLabel("Play Test Tone");
		return;
	}

	status_t status = fTonePlayer.Start();
	if (status != B_OK) {
		BString text;
		text << "Could not start the test tone: " << strerror(status);
		(new BAlert("Error", text.String(), "OK"))->Go();
		return;
	}

	fToneButton->SetLabel("Stop Test Tone");
}
