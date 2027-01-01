#define QOA_IMPLEMENTATION
#include "AudioManager.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"

#include <nds.h>
#include <p3d-qoa>

extern "C"
{
#include "soundbank.h"
#include "soundbank_bin.h"
}

void AudioManager::init()
{
    // initialize maxmod (for audio and sfx)
    if (!mmInitDefaultMem((mm_addr)soundbank_bin))
    {
        logMessage(LogSeverity::FATAL, "Failed to initialize Maxmod");
    }
    isAudioRegistered = false;

    // load every SFX up front.
    for (mm_word i = 0; i < MSL_NSAMPS; ++i)
    {
        if (mmLoadEffect(i) != 0)
        {
            logMessage(LogSeverity::ERROR, "Failed to load sound effect: " + std::to_string(i));
        }
    }
}

void AudioManager::process()
{
    if (isAudioRegistered)
    {
        mmStreamUpdate();
    }
}

void AudioManager::shutdown()
{
    stopAudio();
}

ae::q20_12_t AudioManager::getDuration()
{
    if (!qp || qp->info.samplerate == 0)
    {
        logMessage(LogSeverity::WARNING, "Called with null or invalid audio stream");
        return ae::q20_12_t{0};
    }
    return ae::q20_12_t{qp->info.samples} / ae::q20_12_t{qp->info.samplerate};
}

ae::q20_12_t AudioManager::getTime()
{
    if (!qp || qp->info.samplerate == 0)
    {
        return ae::q20_12_t{0};
    }
    return ae::q20_12_t{qp->samplePos} / ae::q20_12_t{qp->info.samplerate};
}

int AudioManager::getFrame()
{
    if (!qp)
    {
        return 0;
    }
    return qp->samplePos / QOA_FRAME_LEN;
}

void AudioManager::seekFrame(int frame)
{
    if (!qp || !qp->file)
    {
        logMessage(LogSeverity::WARNING, "Called on null audio player or file");
        return;
    }

    if (frame < 0)
    {
        frame = 0;
    }
    if (frame > (int)qp->info.samples / QOA_FRAME_LEN)
    {
        frame = qp->info.samples / QOA_FRAME_LEN;
    }

    qp->samplePos = frame * QOA_FRAME_LEN;
    qp->sampleDataLen = 0;
    qp->sampleDataPos = 0;

    uint32_t offset = qp->firstFramePos + frame * qoa_max_frame_size(&qp->info);
    fseek(qp->file, offset, SEEK_SET);
}

void AudioManager::setLoop(ae::q20_12_t startTime, ae::q20_12_t endTime)
{
    if (!qp)
    {
        logMessage(LogSeverity::WARNING, "Called with null audio player");
        return;
    }

    isLoopingEnabled = true;

    // use 64-bit integers to prevent overflow
    // .raw_value() returns the number pre-multiplied by 2^12, so we shift right by 12
    int64_t startSample = ((int64_t)startTime.raw_value() * qp->info.samplerate) >> 12;
    startFrame = startSample / QOA_FRAME_LEN;

    if (endTime != ae::q20_12_t{-1})
    {
        int64_t endSample = ((int64_t)endTime.raw_value() * qp->info.samplerate) >> 12;
        endFrame = endSample / QOA_FRAME_LEN;
    }
    else
    {
        endFrame = qp->info.samples / QOA_FRAME_LEN;
    }
}

void AudioManager::loop()
{
    if (!isLoopingEnabled)
    {
        return;
    }

    if (getFrame() >= endFrame)
    {
        // rewind to start time
        seekFrame(startFrame);
    }
}

void AudioManager::rewind()
{
    if (!qp || !qp->file)
    {
        return;
    }

    fseek(qp->file, qp->firstFramePos, SEEK_SET);
    qp->samplePos = 0;
    qp->sampleDataLen = 0;
    qp->sampleDataPos = 0;
}

uint32_t AudioManager::decodeFrame()
{
    if (!qp || !qp->file || !qp->buffer || !qp->sampleData)
    {
        return 0;
    }

    qp->bufferLen = fread(qp->buffer, 1, qoa_max_frame_size(&qp->info), qp->file);

    uint32_t frameLen;
    qoa_decode_frame(qp->buffer, qp->bufferLen, &qp->info, qp->sampleData, &frameLen);
    qp->sampleDataPos = 0;
    qp->sampleDataLen = frameLen;
    return frameLen;
}

uint32_t AudioManager::decode(short* sampleData, int numSamples)
{
    if (!qp || !sampleData)
    {
        return 0;
    }

    int srcIndex = qp->sampleDataPos * qp->info.channels;
    int dstIndex = 0;
    for (int i = 0; i < numSamples; i++)
    {
        // do we have to decode more samples?
        if (qp->sampleDataLen - qp->sampleDataPos == 0)
        {
            // loop audio section
            loop();

            // decode audio
            if (!decodeFrame())
            {
                // loop to the beginning if audio is finished
                rewind();
                decodeFrame();
            }
            srcIndex = 0;
        }

        // write raw 16-bit PCM samples in interleaved channel order
        for (int c = 0; c < (int)qp->info.channels; c++)
        {
            sampleData[dstIndex++] = qp->sampleData[srcIndex++];
        }
        qp->sampleDataPos++;
        qp->samplePos++;
    }
    return numSamples;
}

mm_word AudioManager::audioCallback(mm_word length, mm_addr dest, mm_stream_formats format)
{
    return AudioManager::getInstance().processStream(length, dest, format);
}

mm_word AudioManager::processStream(mm_word length, mm_addr dest, mm_stream_formats format)
{
    if (!qp)
    {
        return 0;
    }

    if (((qp->info.channels == 1) && (format != MM_STREAM_16BIT_MONO)) ||
        ((qp->info.channels == 2) && (format != MM_STREAM_16BIT_STEREO)))
    {
        logMessage(LogSeverity::FATAL,
                   "Audio format from the current audio track does not match the original audio format");
    }

    uint32_t decoded = decode((short*)dest, length);
    return decoded;
}

void AudioManager::registerAudio(std::string path, ae::q20_12_t loopStartTime, ae::q20_12_t loopEndTime)
{
    if (isAudioRegistered || qp)
    {
        stopAudio();
    }

    // open header
    FILE* file = fopen(path.c_str(), "rb");
    if (!file)
    {
        logMessage(LogSeverity::WARNING, "Failed to open audio file: " + path);
        return;
    }

    // read header
    uint8_t header[QOA_MIN_FILESIZE];
    int read = fread(header, QOA_MIN_FILESIZE, 1, file);
    if (!read)
    {
        logMessage(LogSeverity::ERROR, "Failed to read QOA header from: " + path);
        fclose(file);
        return;
    }

    // decode header
    qoa_desc qoa;
    uint32_t firstFramePos = qoa_decode_header(header, QOA_MIN_FILESIZE, &qoa);
    if (!firstFramePos)
    {
        logMessage(LogSeverity::ERROR, "Failed to decode QOA header from: " + path);
        fclose(file);
        return;
    }

    // rewind file back to beginning of the first frame
    fseek(file, firstFramePos, SEEK_SET);

    // allocate one chunk of memory for the qoaplay_desc struct, the sample data
    // for one frame and a buffer to hold one frame of encoded data.
    uint32_t bufferSize = qoa_max_frame_size(&qoa);
    uint32_t sampleDataSize = qoa.channels * QOA_FRAME_LEN * sizeof(short) * 2;

    qp = (QoaPlayDesc*)malloc(sizeof(QoaPlayDesc) + bufferSize + sampleDataSize);
    if (!qp)
    {
        logMessage(LogSeverity::ERROR, "Failed to allocate memory for QOA player: " + path);
        fclose(file);
        return;
    }
    memset(qp, 0, sizeof(QoaPlayDesc));

    // set qoaplay_desc values
    qp->firstFramePos = firstFramePos;
    qp->file = file;
    qp->buffer = ((uint8_t*)qp) + sizeof(QoaPlayDesc);
    qp->sampleData = (short*)(((uint8_t*)qp) + sizeof(QoaPlayDesc) + bufferSize);

    qp->info.channels = qoa.channels;
    qp->info.samplerate = qoa.samplerate;
    qp->info.samples = qoa.samples;

    // set loop
    setLoop(loopStartTime, loopEndTime);

    // setup maxmod audio
    mm_stream stream{};
    stream.sampling_rate = qoa.samplerate;
    stream.buffer_length = bufferSize;
    stream.callback = audioCallback;
    stream.format = (qoa.channels == 1) ? MM_STREAM_16BIT_MONO : MM_STREAM_16BIT_STEREO;
    stream.timer = MM_TIMER0;
    stream.manual = true;

    mmStreamOpen(&stream);
    mmPause();
    isAudioRegistered = true;
}

void AudioManager::playAudio()
{
    mmResume();
}

void AudioManager::pauseAudio()
{
    mmPause();
}

void AudioManager::stopAudio()
{
    if (qp)
    {
        if (qp->file)
        {
            fclose(qp->file);
            qp->file = nullptr;
        }

        free(qp);
        qp = nullptr;
    }

    isLoopingEnabled = false;
    startFrame = 0;
    endFrame = 0;

    mmStreamClose();
    isAudioRegistered = false;
}

void AudioManager::playSFX(SFX sfx, int volume, int panning)
{
    mm_sound_effect effect{};
    effect.id = (int)sfx;
    effect.rate = (int)(1.0f * (1 << 10));
    effect.handle = 0;
    effect.volume = volume;
    effect.panning = panning;
    if (mmEffectEx(&effect) == MM_SFXHAND_INVALID)
    {
        logMessage(LogSeverity::WARNING, "Failed to play sound effect: " + std::to_string(static_cast<int>(sfx)));
    }
}

void AudioManager::stopSFX()
{
    mmEffectCancelAll();
}
