## Haiku Generic Makefile v2.6 ##

NAME = AudioRecorder

TYPE = APP

APP_MIME_SIG = application/x-vnd.PiratiDelFrico-AudioRecorder

SRCS = main.cpp AudioRecorderApp.cpp AudioRecorderWindow.cpp \
	WaveformView.cpp WavRecorder.cpp TonePlayer.cpp

RDEFS =

RSRCS =

LIBS = be media tracker $(STDCPPLIBS)

LIBPATHS =

SYSTEM_INCLUDE_PATHS =

LOCAL_INCLUDE_PATHS =

OPTIMIZE :=

LOCALES =

DEFINES =

WARNINGS =

SYMBOLS :=

DEBUGGER :=

COMPILER_FLAGS =

LINKER_FLAGS =

APP_VERSION :=

INSTALL_DIR =

TARGET_DIR =

DRIVER_PATH =

## Include the Makefile-Engine
DEVEL_DIRECTORY := \
	$(shell findpaths -r "makefile_engine" B_FIND_PATH_DEVELOP_DIRECTORY)
include $(DEVEL_DIRECTORY)/etc/makefile-engine
