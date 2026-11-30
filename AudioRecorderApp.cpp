#include "AudioRecorderApp.h"

#include "AudioRecorderWindow.h"


AudioRecorderApp::AudioRecorderApp()
	:
	BApplication("application/x-vnd.PiratiDelFrico-AudioRecorder"),
	fWindow(NULL)
{
}


void
AudioRecorderApp::ReadyToRun()
{
	fWindow = new AudioRecorderWindow();
	fWindow->Show();
}
