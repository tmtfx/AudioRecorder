#ifndef AUDIO_RECORDER_APP_H
#define AUDIO_RECORDER_APP_H

#include <Application.h>

class AudioRecorderWindow;


class AudioRecorderApp : public BApplication {
public:
								AudioRecorderApp();

	virtual	void				ReadyToRun();

private:
			AudioRecorderWindow*	fWindow;
};

#endif
