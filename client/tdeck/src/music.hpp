#pragma once
#include <AudioFileSourceSD.h>
#include <AudioFileSourcePROGMEM.h>
#include <AudioGeneratorMP3.h>
#include <AudioGeneratorWAV.h>
#include <esp_codec.h>
#include <memory>
#include <atomic>
#include <array>

namespace alarm_audio {
// One second of 16 kHz, unsigned 8-bit PCM. The WAV contains two short
// 1 kHz beeps with a pause so it can be repeated until dismissed.
constexpr auto makeWave() {
    constexpr unsigned rate = 16000;
    std::array<uint8_t, 44 + rate> wave {};
    constexpr uint8_t header[] {
        'R', 'I', 'F', 'F', 0xa4, 0x3e, 0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
        0x80, 0x3e, 0, 0, 0x80, 0x3e, 0, 0, 1, 0, 8, 0,
        'd', 'a', 't', 'a', 0x80, 0x3e, 0, 0
    };
    for (unsigned i = 0; i < sizeof(header); ++i) {
        wave[i] = header[i];
    }
    for (unsigned i = 0; i < rate; ++i) {
        const bool beep = i < 2400 || (i >= 4000 && i < 6400);
        wave[44 + i] = beep ? (i % 16 < 8 ? 216 : 40) : 128;
    }
    return wave;
}
inline constexpr auto wave = makeWave();
}

class MusicOutput : public AudioOutput {
    EspCodec codec;
    bool initialized = false, running = false;
    int rate = 16000;
    int16_t block[256][2] { };
    size_t used = 0;

public:
    bool full = false;
    void flush() override {
        if (running && used) {
            codec.write((uint8_t*)block, used * 4);
        }
        used = 0;
    }

    bool begin() override {
        if (!initialized) {
            codec.setPins(38, 39, 18, 40, 17);
            initialized = codec.begin(Wire, 0x18, CODEC_TYPE_ES8311);
            if (!initialized) {
                return false;
            }
        }
        codec.close();
        running = codec.open(16, 2, rate) == 0;
        codec.setVolume(65);
        return running;
    }
    bool SetRate(int hz) override {
        if (hz <= 0) {
            return false;
        }
        rate = hz;
        return !running || begin();
    }
    bool ConsumeSample(int16_t sample[2]) override {
        if (!running || full) {
            return false;
        }
        int16_t stereo[2] = { sample[0], sample[1] };
        MakeSampleStereo16(stereo);
        block[used][0]   = stereo[0];
        block[used++][1] = stereo[1];
        if (used == 256) {
            flush();
            full = true;
        }
        return true;
    }
    bool stop() override {
        flush();
        if (running) {
            codec.close();
        }
        running = false;
        return true;
    }
};
struct Music {
    MusicOutput output;
    std::unique_ptr<AudioGenerator> decoder;
    AudioFileSourceSD source;
    AudioFileSourcePROGMEM alarmSource;
    std::atomic<bool> stopping { false };
    std::atomic<bool> workerDone { true };

    bool finished() const { return decoder && workerDone.load(); }

    static void pump(void* arg) {
        auto& music = *static_cast<Music*>(arg);
        while (!music.stopping.load()) {
            music.output.full = false;
            if (!music.decoder->loop()) {
                break;
            }
        }
        music.workerDone.store(true);
        vTaskDelete(nullptr);
    }

    bool start(const std::string& path, bool mp3) {
        stop();
        return source.open(path.c_str()) && startDecoder(source, mp3);
    }
    bool startAlarm() {
        stop();
        return alarmSource.open(alarm_audio::wave.data(), alarm_audio::wave.size())
            && startDecoder(alarmSource, false);
    }
    void stop() {
        stopping.store(true);
        while (!workerDone.load()) {
            vTaskDelay(1);
        }
        if (decoder) {
            decoder->stop();
            decoder.reset();
        }
        source.close();
        alarmSource.close();
        output.stop();
    }

private:
    bool startDecoder(AudioFileSource& input, bool mp3) {
        decoder.reset(mp3 ? static_cast<AudioGenerator*>(new AudioGeneratorMP3)
                          : new AudioGeneratorWAV);
        if (decoder->begin(&input, &output)) {
            stopping.store(false);
            workerDone.store(false);
            if (xTaskCreate(pump, "tdeck-audio", 8192, this, 2, nullptr) == pdPASS) {
                return true;
            }
            workerDone.store(true);
        }
        stop();
        return false;
    }
};
