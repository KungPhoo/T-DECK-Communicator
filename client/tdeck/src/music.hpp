#pragma once
#include <AudioFileSourceSD.h>
#include <AudioGeneratorMP3.h>
#include <AudioGeneratorWAV.h>
#include <esp_codec.h>
#include <memory>
#include <atomic>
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
        if (!source.open(path.c_str())) {
            return false;
        }
        decoder.reset(mp3 ? static_cast<AudioGenerator*>(new AudioGeneratorMP3)
                          : new AudioGeneratorWAV);
        if (decoder->begin(&source, &output)) {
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
        output.stop();
    }
};
