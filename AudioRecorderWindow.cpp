#include "AudioRecorderWindow.h"

#include <Alert.h>
#include <Application.h>
#include <Button.h>
#include <FilePanel.h>
#include <LayoutBuilder.h>
#include <MediaRoster.h>
#include <MediaTheme.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <Message.h>
#include <MessageRunner.h>
#include <ParameterWeb.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <ScrollBar.h>
#include <ScrollView.h>
#include <StringView.h>
#include <TextControl.h>

#include "WaveformView.h"

#include <algorithm>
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


// BMediaRoster::StartControlPanel() assumes the node's add-on is itself a
// launchable standalone application, which is never true for Haiku's
// generic multi_audio/USB audio driver nodes -- it fails with B_BAD_VALUE
// on every card. Haiku's own Media preferences doesn't use it either: it
// builds its own small window from the node's BParameterWeb instead
// (see MediaWindow::_MakeParamView() in the Haiku source). Mirror that
// here; this window owns the parameter web and deletes it on close.
class MixerWindow : public BWindow {
public:
	MixerWindow(const char* title, BParameterWeb* web, BView* paramView)
		:
		BWindow(BRect(150, 150, 450, 450), title, B_TITLED_WINDOW,
			B_AUTO_UPDATE_SIZE_LIMITS | B_NOT_ZOOMABLE),
		fWeb(web),
		fParamView(paramView)
	{
		// BMediaTheme::ViewFor() has no idea how big our window is going to
		// be, so for the common single-group case it just force-resizes the
		// BScrollView to a hardcoded 600x400. Measure the actual control
		// group it wraps (a real, layout-aware BGroupView) and shrink the
		// scroll view to that instead, so the window doesn't open far
		// larger than its controls need.
		BScrollView* scrollView = dynamic_cast<BScrollView*>(paramView);
		BView* target = scrollView != NULL ? scrollView->Target() : NULL;
		if (target != NULL) {
			BSize preferred = target->PreferredSize();
			scrollView->ResizeTo(
				std::min(preferred.width + B_V_SCROLL_BAR_WIDTH, 600.0f),
				std::min(preferred.height + B_H_SCROLL_BAR_HEIGHT, 500.0f));
		}

		BLayoutBuilder::Group<>(this, B_VERTICAL).Add(paramView);

		// B_AUTO_UPDATE_SIZE_LIMITS only keeps the min/max size in sync
		// with the layout -- it doesn't resize the window itself, so
		// without this the window stayed at the hardcoded frame above
		// instead of matching the actual panel content.
		ResizeToPreferred();
	}

	virtual bool QuitRequested()
	{
		// A view still attached to its window can't be deleted directly
		// (Haiku's debugger traps that: "Call RemoveSelf first"), and we
		// want it gone before fWeb anyway, since its controls are built
		// directly on top of fWeb's BParameter objects.
		fParamView->RemoveSelf();
		delete fParamView;
		fParamView = NULL;
		delete fWeb;
		return true;
	}

private:
	BParameterWeb*	fWeb;
	BView*			fParamView;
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

			BParameterWeb* web = NULL;
			status_t status = BMediaRoster::Roster()->GetParameterWebFor(
				fInputs[index].node, &web);
			BView* paramView = (status == B_OK && web != NULL)
				? BMediaTheme::ViewFor(web) : NULL;

			if (paramView == NULL) {
				delete web;
				(new BAlert("Error",
					"This device does not provide any mixer controls.",
					"OK"))->Go();
				break;
			}

			MixerWindow* mixerWindow = new MixerWindow(
				fInputs[index].name.String(), web, paramView);
			mixerWindow->Show();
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
