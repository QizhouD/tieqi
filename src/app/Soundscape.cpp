#include "app/Soundscape.h"

#include <array>
#include <string>

namespace tq {
namespace {

struct Voice {
    const char *name;
    int variants;
    float volume;
    // The most of these started in one tick; the loudest win.
    int most;
    // Seconds before another of these may start, so that one voice is not heard on top of itself.
    float gap;
};

constexpr std::array<Voice, Soundscape::kKinds> kVoices{{
    {"musket", 3, 92.f, 5, 0.f},
    {"handgun", 2, 80.f, 4, 0.f},
    {"clash", 4, 46.f, 2, 0.f},
    {"hit", 3, 62.f, 2, 0.f},
    {"fall", 2, 66.f, 2, 0.f},
    {"neigh", 2, 56.f, 1, 1.6f},
    {"cry", 10, 52.f, 1, 0.28f},
}};

} // namespace

void Soundscape::reset() {
    pending_.clear();
    rest_.fill(0.f);
    hooves_ = melee_ = 0.f;
}

float Soundscape::next() {
    noise_ = noise_ * 1664525u + 1013904223u;
    return static_cast<float>(noise_ >> 8) / 16777216.f;
}

void Soundscape::onTick(const Listener &ear, const SoldierLayer &soldiers, const std::vector<SoldierPose> &poses) {
    std::array<std::vector<Pending>, kVoices.size()> heardNow;
    const auto note = [&](std::size_t voice, const SoldierCue &cue, float gain) {
        const float loud = heard(ear, cue.pos) * gain;
        if (loud < 0.03f) {
            return;
        }
        heardNow[voice].push_back({kVoices[voice].name, kVoices[voice].variants,
                                   kVoices[voice].volume * std::min(loud, 1.f), panOf(ear, cue.pos), cue.delay, voice});
    };
    for (const SoldierCue &cue : soldiers.cues()) {
        switch (cue.type) {
        case SoldierCue::Type::Shot:
            note(cue.side == Side::Ming ? 1 : 0, cue, 1.f);
            break;
        case SoldierCue::Type::Clash:
            note(2, cue, 0.6f + 0.4f * next());
            break;
        case SoldierCue::Type::Wound:
            note(3, cue, 0.5f + 0.5f * cue.power);
            break;
        case SoldierCue::Type::Trample:
            note(3, cue, 1.1f);
            break;
        case SoldierCue::Type::Death:
            note(4, cue, 0.6f + 0.3f * cue.power);
            if (next() < 0.45f) {
                note(6, cue, 0.8f);
            }
            break;
        case SoldierCue::Type::Neigh:
            note(5, cue, cue.power);
            break;
        case SoldierCue::Type::Ball:
        case SoldierCue::Type::Drop:
            break;
        }
    }
    for (std::size_t voice = 0; voice < kVoices.size(); ++voice) {
        std::vector<Pending> &list = heardNow[voice];
        std::stable_sort(list.begin(), list.end(),
                         [](const Pending &a, const Pending &b) { return a.volume > b.volume; });
        list.resize(std::min(list.size(), static_cast<std::size_t>(kVoices[voice].most)));
        pending_.insert(pending_.end(), list.begin(), list.end());
    }
    float riding = 0.f;
    float fighting = 0.f;
    for (const SoldierPose &pose : poses) {
        const bool horse = mountedFigure(pose.figure) || pose.figure == Figure::Horse;
        if (horse && pose.speed > 1.5f) {
            riding += heard(ear, pose.pos) * std::min(1.f, pose.speed / 7.f);
        }
        if (pose.clip == Clip::AttackA || pose.clip == Clip::AttackB || pose.clip == Clip::Hit ||
            pose.clip == Clip::Sweep) {
            fighting += heard(ear, pose.pos);
        }
    }
    hooves_ = std::min(1.f, std::sqrt(riding / 45.f));
    melee_ = std::min(1.f, std::sqrt(fighting / 26.f));
}

void Soundscape::update(AudioManager &audio, float seconds, bool holding) {
    if (holding) {
        pending_.clear();
    }
    for (float &rest : rest_) {
        rest = std::max(0.f, rest - seconds);
    }
    for (Pending &sound : pending_) {
        sound.wait -= seconds;
        if (sound.wait <= 0.f) {
            if (rest_[sound.voice] > 0.f) {
                continue;
            }
            rest_[sound.voice] = kVoices[sound.voice].gap;
            // Never the same take twice in a row.
            int &last = last_[sound.voice];
            const int step = 1 + static_cast<int>(next() * static_cast<float>(sound.variants - 1));
            last = (last + std::min(step, sound.variants - 1)) % sound.variants;
            const int variant = 1 + last;
            audio.playAt(std::string(sound.name) + "_" + std::to_string(variant),
                         sound.volume * (0.85f + 0.15f * next()), 0.9f + 0.22f * next(), sound.pan);
        }
    }
    std::erase_if(pending_, [](const Pending &sound) { return sound.wait <= 0.f; });
    const auto ease = [seconds](float &now, float goal, float rate) {
        now += (goal - now) * std::min(1.f, seconds * rate);
    };
    ease(hoovesNow_, holding ? 0.f : hooves_, 5.f);
    ease(meleeNow_, holding ? 0.f : melee_, 4.f);
    ease(windNow_, 1.f, 1.f);
    audio.loop("hooves", hoovesNow_ * 82.f);
    audio.loop("melee", meleeNow_ * 62.f);
    audio.loop("crowd", meleeNow_ * 58.f);
    audio.loop("wind", windNow_ * 13.f);
}

} // namespace tq
