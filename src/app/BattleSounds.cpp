#include "app/BattleSounds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <random>

namespace tq {
namespace {

constexpr float kTau = 2.f * std::numbers::pi_v<float>;

using Wave = std::vector<float>;

class Maker {
  public:
    Maker(unsigned rate, std::uint32_t seed) : rate_(static_cast<float>(rate)), rng_(seed) {}

    Wave silence(float seconds) const { return Wave(static_cast<std::size_t>(seconds * rate_), 0.f); }
    float white() { return unit_(rng_) * 2.f - 1.f; }
    float between(float low, float high) { return low + (high - low) * unit_(rng_); }
    float rate() const { return rate_; }

    // Adds value(t) from a start time for a duration.
    void add(Wave &wave, float start, float seconds, const std::function<float(float)> &value) const {
        const auto first = static_cast<std::size_t>(std::max(0.f, start) * rate_);
        const auto count = static_cast<std::size_t>(seconds * rate_);
        for (std::size_t i = 0; i < count && first + i < wave.size(); ++i) {
            wave[first + i] += value(static_cast<float>(i) / rate_);
        }
    }

  private:
    float rate_;
    std::mt19937 rng_;
    std::uniform_real_distribution<float> unit_{0.f, 1.f};
};

// A state-variable filter that can sweep.
class Filter {
  public:
    explicit Filter(float rate) : rate_(rate) {}
    void step(float input, float hertz, float q) {
        const float g = std::tan(std::numbers::pi_v<float> * std::clamp(hertz, 10.f, rate_ * 0.45f) / rate_);
        const float k = 1.f / q;
        const float a1 = 1.f / (1.f + g * (g + k));
        const float v3 = input - ic2_;
        const float v1 = a1 * ic1_ + g * a1 * v3;
        const float v2 = ic2_ + g * a1 * ic1_ + g * g * a1 * v3;
        ic1_ = 2.f * v1 - ic1_;
        ic2_ = 2.f * v2 - ic2_;
        band = v1 * k;
        low = v2;
        high = input - k * v1 - v2;
    }
    float band = 0.f;
    float low = 0.f;
    float high = 0.f;

  private:
    float rate_;
    float ic1_ = 0.f;
    float ic2_ = 0.f;
};

void level(Wave &wave, float peak) {
    float most = 1e-6f;
    for (const float v : wave) {
        most = std::max(most, std::abs(v));
    }
    for (float &v : wave) {
        v *= peak / most;
    }
}

// Rounds off peaks, for weight without clipping.
void press(Wave &wave, float drive) {
    for (float &v : wave) {
        v = std::tanh(v * drive);
    }
}

// Echo off the hills.
void echo(const Maker &make, Wave &wave, std::initializer_list<std::array<float, 2>> taps) {
    const Wave dry = wave;
    for (const auto &[seconds, gain] : taps) {
        const auto shift = static_cast<std::size_t>(seconds * make.rate());
        float smoothed = 0.f;
        for (std::size_t i = shift; i < wave.size(); ++i) {
            smoothed += (dry[i - shift] - smoothed) * 0.16f;
            wave[i] += smoothed * gain;
        }
    }
}

// The end runs into the beginning, so the loop has no seam.
void loopEnds(Wave &wave, std::size_t overlap) {
    if (wave.size() <= overlap * 2) {
        return;
    }
    const std::size_t body = wave.size() - overlap;
    for (std::size_t i = 0; i < overlap; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(overlap);
        wave[i] = wave[i] * std::sqrt(t) + wave[body + i] * std::sqrt(1.f - t);
    }
    wave.resize(body);
}

NamedSound finish(std::string name, Wave wave, float peak) {
    level(wave, peak);
    NamedSound sound;
    sound.name = std::move(name);
    sound.pcm.reserve(wave.size());
    for (const float v : wave) {
        sound.pcm.push_back(static_cast<std::int16_t>(std::lround(std::clamp(v, -1.f, 1.f) * 32767.f)));
    }
    return sound;
}

// Black powder: a hard crack, a chest-deep thump, then air and echo.
Wave gun(std::uint32_t seed, unsigned rate, float weight) {
    Maker make(rate, seed);
    Wave wave = make.silence(1.5f);
    const float tone = make.between(0.85f, 1.18f);
    Filter crack(make.rate());
    make.add(wave, 0.f, 0.12f, [&](float t) {
        crack.step(make.white(), 2600.f * tone, 0.8f);
        return (crack.band * 1.6f + crack.high * 0.5f) * std::exp(-t * 60.f);
    });
    float phase = 0.f;
    make.add(wave, 0.f, 0.5f, [&](float t) {
        phase += kTau * (46.f + 120.f * std::exp(-t * 26.f)) * tone / make.rate();
        return std::sin(phase) * std::exp(-t * 9.f) * 1.25f * weight;
    });
    Filter body(make.rate());
    make.add(wave, 0.002f, 1.2f, [&](float t) {
        body.step(make.white(), 260.f + 1700.f * std::exp(-t * 11.f), 0.7f);
        return body.low * std::exp(-t * 5.2f) * 1.5f;
    });
    press(wave, 1.9f);
    echo(make, wave, {{0.19f, 0.34f}, {0.33f, 0.22f}, {0.52f, 0.14f}});
    return wave;
}

// Steel on steel: a cluster of partials that do not belong together, struck twice.
Wave clash(std::uint32_t seed, unsigned rate) {
    Maker make(rate, seed);
    Wave wave = make.silence(0.7f);
    const float base = make.between(900.f, 1500.f);
    const auto strike = [&](float at, float gain) {
        for (const float ratio : {1.f, 1.47f, 2.09f, 2.56f, 3.39f, 4.08f, 5.2f, 6.7f}) {
            const float hertz = base * ratio * make.between(0.97f, 1.03f);
            const float decay = make.between(7.f, 15.f) * (0.6f + ratio * 0.35f);
            const float amount = gain * make.between(0.4f, 1.f) / std::sqrt(ratio);
            const float offset = make.between(0.f, kTau);
            make.add(wave, at, 0.6f,
                     [=](float t) { return std::sin(kTau * hertz * t + offset) * std::exp(-t * decay) * amount; });
        }
        Filter scrape(make.rate());
        make.add(wave, at, 0.06f, [&](float t) {
            scrape.step(make.white(), 4200.f, 0.9f);
            return scrape.band * std::exp(-t * 55.f) * 2.2f * gain;
        });
    };
    strike(0.f, 1.f);
    strike(make.between(0.05f, 0.1f), 0.45f);
    return wave;
}

// A blow on armour and body.
Wave hit(std::uint32_t seed, unsigned rate) {
    Maker make(rate, seed);
    Wave wave = make.silence(0.35f);
    float phase = 0.f;
    const float base = make.between(75.f, 110.f);
    make.add(wave, 0.f, 0.25f, [&](float t) {
        phase += kTau * base * (1.f + 1.4f * std::exp(-t * 40.f)) / make.rate();
        return std::sin(phase) * std::exp(-t * 24.f);
    });
    Filter body(make.rate());
    make.add(wave, 0.f, 0.2f, [&](float t) {
        body.step(make.white(), 900.f, 0.9f);
        return (body.low * 0.9f + body.band * 0.5f) * std::exp(-t * 34.f);
    });
    for (int i = 0; i < 5; ++i) {
        const float hertz = make.between(1800.f, 4200.f);
        make.add(wave, make.between(0.f, 0.05f), 0.08f,
                 [=](float t) { return std::sin(kTau * hertz * t) * std::exp(-t * 60.f) * 0.16f; });
    }
    return wave;
}

// A body and its harness come down.
Wave fall(std::uint32_t seed, unsigned rate) {
    Maker make(rate, seed);
    Wave wave = make.silence(0.8f);
    for (const float at : {0.f, 0.13f, 0.24f}) {
        const Wave part = hit(seed + static_cast<std::uint32_t>(at * 100.f), rate);
        const auto shift = static_cast<std::size_t>(at * make.rate());
        for (std::size_t i = 0; i < part.size() && shift + i < wave.size(); ++i) {
            wave[shift + i] += part[i] * (at == 0.f ? 1.f : 0.45f);
        }
    }
    Filter earth(make.rate());
    make.add(wave, 0.02f, 0.6f, [&](float t) {
        earth.step(make.white(), 420.f, 0.7f);
        return earth.low * std::exp(-t * 8.f) * 0.7f;
    });
    return wave;
}

// A voice: a rough glottal pulse through the formants of an open vowel.
void voice(Maker &make, Wave &wave, float at, float seconds, float pitch, float rise, float gain, float open) {
    Filter f1(make.rate());
    Filter f2(make.rate());
    Filter f3(make.rate());
    const float size = make.between(0.92f, 1.1f);
    const float shake = make.between(4.f, 8.f);
    float phase = make.between(0.f, 1.f);
    float wander = 0.f;
    make.add(wave, at, seconds, [&](float t) {
        const float u = t / seconds;
        wander += (make.white() * 0.05f - wander) * 0.002f;
        const float hertz =
            pitch * (1.f + rise * std::sin(u * 2.6f)) * (1.f + 0.012f * std::sin(kTau * shake * t) + wander);
        phase += hertz / make.rate();
        phase -= std::floor(phase);
        const float pulse = (phase < 0.4f ? std::sin(phase / 0.4f * std::numbers::pi_v<float>) : 0.f) - 0.25f;
        const float source = pulse + make.white() * 0.22f;
        f1.step(source, (480.f + 330.f * open) * size, 6.f);
        f2.step(source, (1000.f + 260.f * open) * size, 8.f);
        f3.step(source, 2650.f * size, 8.f);
        const float shape = std::min(1.f, u / 0.08f) * std::pow(std::max(0.f, 1.f - u), 0.6f);
        return (f1.band + f2.band * 0.6f + f3.band * 0.22f) * shape * gain;
    });
}

Wave cry(std::uint32_t seed, unsigned rate, bool charge) {
    Maker make(rate, seed);
    Wave wave = make.silence(charge ? 1.1f : 0.75f);
    voice(make, wave, 0.f, charge ? 1.f : make.between(0.35f, 0.65f), make.between(150.f, 235.f), charge ? 0.25f : 0.4f,
          1.f, make.between(0.5f, 1.f));
    press(wave, 1.6f);
    echo(make, wave, {{0.11f, 0.2f}});
    return wave;
}

Wave neigh(std::uint32_t seed, unsigned rate) {
    Maker make(rate, seed);
    Wave wave = make.silence(1.25f);
    Filter throat(make.rate());
    Filter nose(make.rate());
    float phase = 0.f;
    const float top = make.between(880.f, 1120.f);
    make.add(wave, 0.f, 1.2f, [&](float t) {
        const float u = t / 1.2f;
        const float tremble = 1.f + 0.11f * std::sin(kTau * (13.f - 4.f * u) * t);
        const float hertz = (top * std::exp(-u * 1.05f) + 160.f * std::sin(std::min(1.f, u * 6.f) * 1.57f)) * tremble;
        phase += hertz / make.rate();
        phase -= std::floor(phase);
        const float source = (phase * 2.f - 1.f) * 0.7f + make.white() * 0.28f;
        throat.step(source, 1300.f + 500.f * (1.f - u), 3.f);
        nose.step(source, 2700.f, 4.f);
        const float shape =
            std::min(1.f, u / 0.05f) * std::pow(1.f - u, 0.8f) * (0.72f + 0.28f * std::sin(kTau * 13.f * t));
        return (throat.band + nose.band * 0.5f) * shape;
    });
    echo(make, wave, {{0.16f, 0.18f}});
    return wave;
}

// Many horses at the gallop: broken triplets on dry ground, with harness.
Wave hooves(unsigned rate) {
    Maker make(rate, 4021u);
    constexpr float kLength = 4.4f;
    Wave wave = make.silence(kLength);
    for (int horse = 0; horse < 13; ++horse) {
        const float beat = make.between(0.36f, 0.47f);
        const float gain = make.between(0.35f, 1.f);
        for (float at = make.between(0.f, beat); at < kLength - 0.2f; at += beat) {
            for (const float step : {0.f, 0.24f, 0.45f}) {
                const float base = make.between(58.f, 98.f);
                const float loud = gain * make.between(0.6f, 1.f);
                make.add(wave, at + step * beat + make.between(0.f, 0.012f), 0.12f, [=](float t) {
                    return std::sin(kTau * base * t * (1.f + std::exp(-t * 60.f))) * std::exp(-t * 34.f) * loud;
                });
                Filter clod(make.rate());
                make.add(wave, at + step * beat, 0.05f, [&](float t) {
                    clod.step(make.white(), 1100.f, 0.8f);
                    return clod.band * std::exp(-t * 70.f) * loud * 0.8f;
                });
            }
        }
    }
    Filter earth(make.rate());
    make.add(wave, 0.f, kLength, [&](float) {
        earth.step(make.white(), 95.f, 0.8f);
        return earth.low * 0.9f;
    });
    press(wave, 0.6f);
    loopEnds(wave, static_cast<std::size_t>(0.4f * make.rate()));
    return wave;
}

// Men shouting and fighting, some way off.
Wave melee(unsigned rate) {
    Maker make(rate, 4177u);
    constexpr float kLength = 7.f;
    Wave wave = make.silence(kLength);
    for (int i = 0; i < 74; ++i) {
        const float seconds = make.between(0.3f, 1.2f);
        voice(make, wave, make.between(0.f, kLength - seconds), seconds, make.between(105.f, 225.f),
              make.between(0.05f, 0.4f), make.between(0.15f, 0.6f), make.between(0.f, 1.f));
    }
    Filter crowd(make.rate());
    make.add(wave, 0.f, kLength, [&](float t) {
        crowd.step(make.white(), 520.f + 120.f * std::sin(t * 1.7f), 1.1f);
        return crowd.band * 0.55f;
    });
    for (int i = 0; i < 26; ++i) {
        const Wave steel = clash(5000u + static_cast<std::uint32_t>(i), rate);
        const auto at = static_cast<std::size_t>(make.between(0.f, kLength - 0.8f) * make.rate());
        const float gain = make.between(0.03f, 0.13f);
        for (std::size_t k = 0; k < steel.size() && at + k < wave.size(); ++k) {
            wave[at + k] += steel[k] * gain;
        }
    }
    press(wave, 0.5f);
    loopEnds(wave, static_cast<std::size_t>(0.6f * make.rate()));
    return wave;
}

// Winter wind over open fields, so the quiet before the charge is not silence.
Wave wind(unsigned rate) {
    Maker make(rate, 4259u);
    constexpr float kLength = 8.f;
    Wave wave = make.silence(kLength);
    Filter air(make.rate());
    Filter whistle(make.rate());
    make.add(wave, 0.f, kLength, [&](float t) {
        const float gust = 0.6f + 0.4f * std::sin(kTau * t / 5.3f) * std::sin(kTau * t / 3.1f + 1.f);
        const float n = make.white();
        air.step(n, 240.f + 260.f * gust, 0.9f);
        whistle.step(n, 820.f + 240.f * gust, 9.f);
        return (air.band + whistle.band * 0.16f * gust) * gust;
    });
    loopEnds(wave, static_cast<std::size_t>(1.f * make.rate()));
    return wave;
}

} // namespace

std::vector<NamedSound> synthesizeBattleSounds(unsigned sampleRate) {
    std::vector<NamedSound> sounds;
    const auto numbered = [](const char *name, std::uint32_t n) { return std::string(name) + "_" + std::to_string(n); };
    for (std::uint32_t n = 1; n <= 3; ++n) {
        sounds.push_back(finish(numbered("musket", n), gun(100u + n, sampleRate, 1.f), 0.92f));
    }
    for (std::uint32_t n = 1; n <= 2; ++n) {
        sounds.push_back(finish(numbered("handgun", n), gun(140u + n, sampleRate, 0.6f), 0.8f));
    }
    for (std::uint32_t n = 1; n <= 4; ++n) {
        sounds.push_back(finish(numbered("clash", n), clash(200u + n, sampleRate), 0.6f));
    }
    for (std::uint32_t n = 1; n <= 3; ++n) {
        sounds.push_back(finish(numbered("hit", n), hit(300u + n, sampleRate), 0.8f));
    }
    for (std::uint32_t n = 1; n <= 2; ++n) {
        sounds.push_back(finish(numbered("fall", n), fall(340u + n, sampleRate), 0.8f));
        sounds.push_back(finish(numbered("neigh", n), neigh(380u + n, sampleRate), 0.6f));
    }
    for (std::uint32_t n = 1; n <= 4; ++n) {
        sounds.push_back(finish(numbered("cry", n), cry(420u + n, sampleRate, n > 2), 0.6f));
    }
    sounds.push_back(finish("hooves", hooves(sampleRate), 0.85f));
    sounds.push_back(finish("melee", melee(sampleRate), 0.8f));
    sounds.push_back(finish("wind", wind(sampleRate), 0.5f));
    return sounds;
}

} // namespace tq
