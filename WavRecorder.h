#ifndef WAV_RECORDER_H
#define WAV_RECORDER_H

#include <File.h>
#include <Locker.h>
#include <MediaDefs.h>
#include <MediaNode.h>
#include <String.h>

#include <vector>

class WavInputNode;


struct audio_input_info {
	media_node	node;
	BString		name;
	bool		is_default;
};


class WavRecorder {
public:
								WavRecorder();
								~WavRecorder();

	static	status_t			ListInputs(std::vector<audio_input_info>& list);

			status_t			Start(const media_node& inputNode,
									const char* path, float sampleRate,
									int32 channelCount);
			void				Stop();

			bool				IsRecording() const { return fRecording; }
			off_t				BytesRecorded() const { return fDataBytes; }
			bigtime_t			StartTime() const { return fStartTime; }

	static	const int32			kScopeSamples = 1024;

			void				CopyScopeBuffer(int16 out[kScopeSamples]) const;

			// Peak level of the current scope window, in dBFS. Returns
			// -1000.0f if the window is pure digital silence.
			float				PeakLevel() const;

private:
	friend class WavInputNode;

			void				_HandleBuffer(void* data, size_t size);

			void				_WriteHeaderPlaceholder();
			void				_FinalizeHeader();

			WavInputNode*		fConsumer;
			media_node			fProducerNode;
			media_source		fProducerSource;
			media_destination	fConsumerDestination;

			BFile				fFile;
			bool				fRecording;

			bool				fFloatFormat;
			int32				fBytesPerSample;
			int32				fChannelCount;
			float				fSampleRate;
			uint32				fByteOrder;

			off_t				fDataBytes;
			bigtime_t			fStartTime;

			off_t				fRiffSizeOffset;
			off_t				fDataSizeOffset;
			off_t				fFactSizeOffset;

			mutable BLocker		fScopeLock;
			int16				fScopeBuffer[kScopeSamples];
			int32				fScopeWritePos;
};

#endif
