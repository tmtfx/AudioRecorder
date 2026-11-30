#include "WavRecorder.h"

#include <Autolock.h>
#include <Buffer.h>
#include <BufferConsumer.h>
#include <ByteOrder.h>
#include <MediaEventLooper.h>
#include <MediaRoster.h>
#include <TimeSource.h>

#include <cmath>
#include <cstdio>
#include <cstring>


// Minimal hand-written BBufferConsumer. We connect it directly to the
// physical audio input's free output via BMediaRoster::Connect(), bypassing
// BMediaRecorder -- see the long comment in WavRecorder::Start() for why.
class WavInputNode : public BMediaEventLooper, public BBufferConsumer {
public:
	WavInputNode(WavRecorder* owner)
		:
		BMediaNode("AudioRecorder consumer"),
		BMediaEventLooper(),
		BBufferConsumer(B_MEDIA_RAW_AUDIO),
		fOwner(owner)
	{
		fInput.node = media_node::null;
		fInput.source = media_source::null;
		fInput.destination.id = 1;
		fInput.destination.port = ControlPort();
		strcpy(fInput.name, "WAV recording input");
	}

	virtual BMediaAddOn* AddOn(int32* id) const
	{
		if (id != NULL)
			*id = -1;
		return NULL;
	}

	virtual void NodeRegistered()
	{
		fInput.node = Node();
		Run();
	}

	virtual void HandleEvent(const media_timed_event* event,
		bigtime_t lateness, bool realTimeEvent)
	{
	}

	virtual status_t HandleMessage(int32 message, const void* data,
		size_t size)
	{
		if (BBufferConsumer::HandleMessage(message, data, size) < 0
			&& BMediaEventLooper::HandleMessage(message, data, size) < 0
			&& BMediaNode::HandleMessage(message, data, size) < 0) {
			HandleBadMessage(message, data, size);
			return B_ERROR;
		}
		return B_OK;
	}

	virtual status_t AcceptFormat(const media_destination& dest,
		media_format* format)
	{
		if (dest != fInput.destination)
			return B_MEDIA_BAD_DESTINATION;
		if (format->type != B_MEDIA_UNKNOWN_TYPE
			&& format->type != B_MEDIA_RAW_AUDIO) {
			return B_MEDIA_BAD_FORMAT;
		}
		format->type = B_MEDIA_RAW_AUDIO;
		return B_OK;
	}

	virtual status_t GetNextInput(int32* cookie, media_input* outInput)
	{
		if (*cookie == 0) {
			*outInput = fInput;
			*cookie = 1;
			return B_OK;
		}
		return B_BAD_INDEX;
	}

	virtual void DisposeInputCookie(int32 cookie)
	{
	}

	// A freshly made connection starts out with data disabled; the
	// producer won't actually send any buffers until we ask it to.
	void SetDataEnabled(bool enabled)
	{
		int32 tag;
		SetOutputEnabled(fInput.source, fInput.destination, enabled, NULL,
			&tag);
	}

	virtual void BufferReceived(BBuffer* buffer)
	{
		if (fOwner != NULL)
			fOwner->_HandleBuffer(buffer->Data(), buffer->SizeUsed());
		buffer->Recycle();
	}

	virtual void ProducerDataStatus(const media_destination& forWhom,
		int32 status, bigtime_t performanceTime)
	{
	}

	virtual status_t GetLatencyFor(const media_destination& forWhom,
		bigtime_t* outLatency, media_node_id* outTimeSource)
	{
		*outLatency = 0;
		*outTimeSource = TimeSource()->ID();
		return B_OK;
	}

	virtual status_t Connected(const media_source& producer,
		const media_destination& where, const media_format& withFormat,
		media_input* outInput)
	{
		fInput.source = producer;
		fInput.format = withFormat;
		*outInput = fInput;
		return B_OK;
	}

	virtual void Disconnected(const media_source& producer,
		const media_destination& where)
	{
		fInput.source = media_source::null;
	}

	virtual status_t FormatChanged(const media_source& producer,
		const media_destination& consumer, int32 tag,
		const media_format& format)
	{
		fInput.format = format;
		return B_OK;
	}

	media_input		fInput;
	WavRecorder*	fOwner;
};


WavRecorder::WavRecorder()
	:
	fConsumer(NULL),
	fRecording(false),
	fFloatFormat(false),
	fBytesPerSample(2),
	fChannelCount(2),
	fSampleRate(44100.0f),
	fByteOrder(B_MEDIA_LITTLE_ENDIAN),
	fDataBytes(0),
	fStartTime(0),
	fRiffSizeOffset(0),
	fDataSizeOffset(0),
	fFactSizeOffset(0),
	fScopeLock("wav scope lock"),
	fScopeWritePos(0)
{
	memset(fScopeBuffer, 0, sizeof(fScopeBuffer));
}


WavRecorder::~WavRecorder()
{
	if (fRecording)
		Stop();
}


status_t
WavRecorder::ListInputs(std::vector<audio_input_info>& list)
{
	list.clear();

	BMediaRoster* roster = BMediaRoster::Roster();
	if (roster == NULL)
		return B_ERROR;

	media_node defaultNode;
	bool haveDefault = roster->GetAudioInput(&defaultNode) == B_OK;

	media_format format;
	format.type = B_MEDIA_RAW_AUDIO;

	live_node_info liveNodes[32];
	int32 count = 32;
	status_t status = roster->GetLiveNodes(liveNodes, &count, NULL, &format,
		NULL, B_BUFFER_PRODUCER | B_PHYSICAL_INPUT);
	if (status != B_OK)
		return status;

	for (int32 i = 0; i < count; i++) {
		audio_input_info info;
		info.node = liveNodes[i].node;
		info.name = liveNodes[i].name;
		info.is_default = haveDefault
			&& liveNodes[i].node.node == defaultNode.node;
		list.push_back(info);
	}

	return B_OK;
}


status_t
WavRecorder::Start(const media_node& inputNode, const char* path,
	float sampleRate, int32 channelCount)
{
	if (fRecording)
		return B_BUSY;

	status_t status = fFile.SetTo(path,
		B_CREATE_FILE | B_ERASE_FILE | B_WRITE_ONLY);
	if (status != B_OK)
		return status;

	BMediaRoster* roster = BMediaRoster::Roster();
	if (roster == NULL) {
		fFile.Unset();
		return B_ERROR;
	}

	// Find a free output on the physical input node ourselves, and connect
	// it straight to our own consumer node via BMediaRoster::Connect().
	//
	// We used to go through BMediaRecorder::Connect(media_node&, ...), the
	// high level convenience wrapper. That consistently failed with
	// B_MEDIA_BAD_SOURCE on every card we tried it on, even though a
	// compatible free output clearly exists (verified independently with
	// GetFreeOutputsFor() + format_is_compatible()). The low-level path
	// below is what every real Haiku recording app actually uses under the
	// hood, and gives us full control over the connection instead of
	// relying on that rarely-exercised helper.
	media_output freeOutputs[8];
	int32 outCount = 8;
	status = roster->GetFreeOutputsFor(inputNode, freeOutputs, 8, &outCount,
		B_MEDIA_RAW_AUDIO);
	if (status != B_OK) {
		fFile.Unset();
		return status;
	}
	if (outCount == 0) {
		fFile.Unset();
		return B_MEDIA_BAD_SOURCE;
	}

	media_format format;
	format.type = B_MEDIA_RAW_AUDIO;
	format.u.raw_audio = media_multi_audio_format::wildcard;
	if (sampleRate > 0)
		format.u.raw_audio.frame_rate = sampleRate;
	if (channelCount > 0)
		format.u.raw_audio.channel_count = channelCount;

	int32 chosen = -1;
	for (int32 i = 0; i < outCount; i++) {
		if (format_is_compatible(freeOutputs[i].format, format)) {
			chosen = i;
			break;
		}
	}
	if (chosen < 0)
		chosen = 0;

	fConsumer = new WavInputNode(this);
	status = roster->RegisterNode(fConsumer);
	if (status != B_OK) {
		delete fConsumer;
		fConsumer = NULL;
		fFile.Unset();
		return status;
	}

	int32 cookie = 0;
	media_input ourInput;
	fConsumer->GetNextInput(&cookie, &ourInput);

	media_output actualOutput;
	media_input actualInput;
	status = roster->Connect(freeOutputs[chosen].source,
		ourInput.destination, &format, &actualOutput, &actualInput);
	if (status != B_OK) {
		roster->UnregisterNode(fConsumer);
		fConsumer->Release();
		fConsumer = NULL;
		fFile.Unset();
		return status;
	}

	fProducerNode = freeOutputs[chosen].node;
	fProducerSource = actualOutput.source;
	fConsumerDestination = actualInput.destination;

	fChannelCount = actualInput.format.u.raw_audio.channel_count;
	fSampleRate = actualInput.format.u.raw_audio.frame_rate;
	fByteOrder = actualInput.format.u.raw_audio.byte_order;

	uint32 sampleFormat = actualInput.format.u.raw_audio.format;
	fBytesPerSample = sampleFormat & media_raw_audio_format::B_AUDIO_SIZE_MASK;
	fFloatFormat = (sampleFormat == media_raw_audio_format::B_AUDIO_FLOAT);

	fDataBytes = 0;
	fScopeWritePos = 0;
	memset(fScopeBuffer, 0, sizeof(fScopeBuffer));

	_WriteHeaderPlaceholder();

	media_node timeSource;
	roster->GetTimeSource(&timeSource);
	roster->SetTimeSourceFor(fConsumer->Node().node, timeSource.node);
	roster->SetTimeSourceFor(fProducerNode.node, timeSource.node);

	status = roster->StartNode(fProducerNode, fConsumer->TimeSource()->Now());
	if (status != B_OK) {
		roster->Disconnect(fProducerNode.node, fProducerSource,
			fConsumer->Node().node, fConsumerDestination);
		roster->UnregisterNode(fConsumer);
		fConsumer->Release();
		fConsumer = NULL;
		fFile.Unset();
		return status;
	}

	fConsumer->SetDataEnabled(true);

	fStartTime = system_time();
	fRecording = true;
	return B_OK;
}


void
WavRecorder::Stop()
{
	if (!fRecording)
		return;

	fConsumer->SetDataEnabled(false);

	BMediaRoster* roster = BMediaRoster::Roster();
	if (roster != NULL) {
		roster->StopNode(fProducerNode, 0, true);
		roster->Disconnect(fProducerNode.node, fProducerSource,
			fConsumer->Node().node, fConsumerDestination);
		roster->UnregisterNode(fConsumer);
	}

	fConsumer->Release();
	fConsumer = NULL;

	_FinalizeHeader();
	fFile.Unset();

	fRecording = false;
}


void
WavRecorder::CopyScopeBuffer(int16 out[kScopeSamples]) const
{
	BAutolock lock(fScopeLock);

	int32 start = fScopeWritePos;
	for (int32 i = 0; i < kScopeSamples; i++)
		out[i] = fScopeBuffer[(start + i) % kScopeSamples];
}


float
WavRecorder::PeakLevel() const
{
	BAutolock lock(fScopeLock);

	int16 peak = 0;
	for (int32 i = 0; i < kScopeSamples; i++) {
		int16 value = fScopeBuffer[i];
		int16 absValue = value < 0 ? (int16)-value : value;
		if (absValue > peak)
			peak = absValue;
	}

	if (peak == 0)
		return -1000.0f;

	return 20.0f * log10f(peak / 32768.0f);
}


void
WavRecorder::_HandleBuffer(void* data, size_t size)
{
	fFile.Write(data, size);
	fDataBytes += size;

	int32 frameSize = fBytesPerSample * fChannelCount;
	if (frameSize <= 0)
		return;

	int32 frameCount = (int32)(size / frameSize);
	if (frameCount <= 0)
		return;

	int32 step = frameCount > kScopeSamples ? frameCount / kScopeSamples : 1;

	BAutolock lock(fScopeLock);

	const uint8* base = (const uint8*)data;
	for (int32 i = 0; i < frameCount; i += step) {
		const uint8* framePtr = base + (off_t)i * frameSize;
		int32 sample = 0;

		if (fFloatFormat) {
			float f;
			memcpy(&f, framePtr, sizeof(float));
			if (fByteOrder != B_MEDIA_HOST_ENDIAN)
				f = B_SWAP_FLOAT(f);
			sample = (int32)(f * 32767.0f);
		} else if (fBytesPerSample == 2) {
			int16 s;
			memcpy(&s, framePtr, sizeof(int16));
			if (fByteOrder != B_MEDIA_HOST_ENDIAN)
				s = (int16)B_SWAP_INT16((uint16)s);
			sample = s;
		} else if (fBytesPerSample == 4) {
			int32 s;
			memcpy(&s, framePtr, sizeof(int32));
			if (fByteOrder != B_MEDIA_HOST_ENDIAN)
				s = (int32)B_SWAP_INT32((uint32)s);
			sample = s >> 16;
		} else if (fBytesPerSample == 1) {
			sample = ((int32)framePtr[0] - 128) * 256;
		}

		if (sample > 32767)
			sample = 32767;
		if (sample < -32768)
			sample = -32768;

		fScopeBuffer[fScopeWritePos] = (int16)sample;
		fScopeWritePos = (fScopeWritePos + 1) % kScopeSamples;
	}
}


void
WavRecorder::_WriteHeaderPlaceholder()
{
	fFile.Seek(0, SEEK_SET);

	uint32 u32;
	uint16 u16;

	fFile.Write("RIFF", 4);
	fRiffSizeOffset = fFile.Position();
	u32 = 0;
	fFile.Write(&u32, 4);
	fFile.Write("WAVE", 4);

	fFile.Write("fmt ", 4);
	uint16 formatTag = fFloatFormat ? 3 : 1;
	uint32 fmtChunkSize = fFloatFormat ? 18 : 16;
	fFile.Write(&fmtChunkSize, 4);

	u16 = formatTag;
	fFile.Write(&u16, 2);
	u16 = (uint16)fChannelCount;
	fFile.Write(&u16, 2);
	u32 = (uint32)fSampleRate;
	fFile.Write(&u32, 4);
	u32 = (uint32)fSampleRate * fChannelCount * fBytesPerSample;
	fFile.Write(&u32, 4);
	u16 = (uint16)(fChannelCount * fBytesPerSample);
	fFile.Write(&u16, 2);
	u16 = (uint16)(fBytesPerSample * 8);
	fFile.Write(&u16, 2);
	if (fFloatFormat) {
		u16 = 0;
		fFile.Write(&u16, 2);
	}

	if (fFloatFormat) {
		fFile.Write("fact", 4);
		u32 = 4;
		fFile.Write(&u32, 4);
		fFactSizeOffset = fFile.Position();
		u32 = 0;
		fFile.Write(&u32, 4);
	}

	fFile.Write("data", 4);
	fDataSizeOffset = fFile.Position();
	u32 = 0;
	fFile.Write(&u32, 4);
}


void
WavRecorder::_FinalizeHeader()
{
	off_t fileSize = fFile.Seek(0, SEEK_END);

	uint32 u32 = (uint32)(fileSize - 8);
	fFile.Seek(fRiffSizeOffset, SEEK_SET);
	fFile.Write(&u32, 4);

	u32 = (uint32)fDataBytes;
	fFile.Seek(fDataSizeOffset, SEEK_SET);
	fFile.Write(&u32, 4);

	if (fFloatFormat) {
		uint32 frameSize = fChannelCount * fBytesPerSample;
		uint32 sampleLength = frameSize > 0
			? (uint32)(fDataBytes / frameSize) : 0;
		fFile.Seek(fFactSizeOffset, SEEK_SET);
		fFile.Write(&sampleLength, 4);
	}
}
