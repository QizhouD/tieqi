#include "app/App.h"

#include "app/Keys.h"
#include "app/OpeningView.h"
#include "app/PerfReport.h"
#include "app/SaveData.h"
#include "app/TextStyle.h"
#include "core/rules/Constants.h"
#include "data/Replay.h"

#include <SFML/System/Clock.hpp>
#ifdef TQ_DEV_TOOLS
#include <SFML/Window/Keyboard.hpp>
#endif
#include <SFML/System/String.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace tq {
namespace {
// Films play at 30 frames a second.
constexpr float kFilmStep = 1.f / 30.f;
// The frame rate report runs a whole battle, so it takes the fastest speed.
constexpr float kPerfSpeed = 4.f;

sf::String utf8(std::string_view text) { return sf::String::fromUtf8(text.begin(), text.end()); }

void playEventAudio(AudioManager &audio, const Event &event) {
    switch (event.type) {
    case Event::Type::Impact: {
        const float intensity = std::min(1.f, 0.4f + 0.25f * event.value);
        audio.play("thud", intensity * 100.f);
        break;
    }
    case Event::Type::Broken:
        audio.play("rout");
        break;
    case Event::Type::PhaseChanged:
    case Event::Type::Reinforcement:
        audio.play("drum");
        break;
    default:
        break;
    }
}

} // namespace

App::App(std::filesystem::path root, LaunchOptions options, std::filesystem::path executableDir)
    : root_(std::move(root)), settingsFile_(executableDir / "settings.txt") {
    std::uint64_t seed = options.seed;
    bool ai = true;
    std::string difficulty = options.difficulty;
    if (!options.replay.empty()) {
        Replay replay = loadReplay(options.replay);
        if (!options.scenarioSet) {
            options.scenario = replay.scenario;
        }
        if (!options.seedSet) {
            seed = replay.seed;
        }
        ai = replay.ai;
        if (difficulty.empty()) {
            difficulty = replay.difficulty;
        }
        replaying_ = true;
        replay_ = std::move(replay.commands);
        std::stable_sort(replay_.begin(), replay_.end(),
                         [](const ReplayCommand &left, const ReplayCommand &right) { return left.tick < right.tick; });
    }

    // Repeatable runs also draw the same numbers when a script starts another battle.
    if (!opensOnGivenNumber(options)) {
        std::random_device entropy;
        numbers_.seed((static_cast<std::uint64_t>(entropy()) << 32) ^ entropy());
        seed = drawBattleNumber(numbers_, std::nullopt);
    }

    data_ = loadGameData(root_ / "data", options.scenario + ".json");
    writtenDefs_ = data_.defs;
    writtenScenario_ = data_.scenario;
    en_ = loadStrings(root_ / "data" / "strings" / "en.json", &data_.zhHant);
    if (options.timeScale) {
        data_.config.timeScale = *options.timeScale;
    }

    language_ = shippedLanguage(data_.config.language);
    speed_ = data_.config.defaultSpeed;
    perf_ = options.perf;
    reducedMotion_ = data_.config.reducedMotion;
    audio_.setMasterVolume(70.f);

    SaveData saved;
    if (saved.load(settingsFile_)) {
        language_ = shippedLanguage(saved.language);
        reducedMotion_ = saved.reducedMotion;
        savedDifficulty_ = saved.difficulty;
        audio_.setMasterVolume(saved.volume);
        const auto &speeds = data_.config.playerSpeeds;
        if (std::find(speeds.begin(), speeds.end(), saved.speed) != speeds.end()) {
            speed_ = saved.speed;
        }
    }
    if (perf_) {
        speed_ = kPerfSpeed;
    }
    audio_.setMuted(!data_.config.sound || audio_.masterVolume() <= 0.f);
    audio_.loadDefaults(root_ / "assets" / "audio");

    if (!difficulty.empty()) {
        if (!useDifficulty(difficulty)) {
            throw std::runtime_error("unknown difficulty: " + difficulty);
        }
    } else if (!opensOnGivenNumber(options)) {
        useDifficulty(savedDifficulty_);
    }

    seed_ = seed;
    aiEnabled_ = ai;
    freezeAt_ = options.freezeAt;
    startView_ = options.startView;
    BattleOptions battleOptions;
    battleOptions.aiEnabled = aiEnabled_;
    battle_.emplace(data_.defs, data_.scenario, seed_, battleOptions);

    window_.open(utf8(active().text("game.title")));
    const MapDef &map = data_.scenario.map;
    window_.setWorld({static_cast<unsigned>(map.width), static_cast<unsigned>(map.height)});
    window_.snapCamera({map.width * 0.5f, map.height * 0.5f});
    camera_.setZoom(startZoom(data_, startView_));
    const TextStyle title = textStyle(active().language, TextRole::Title);
    mapView_.build(data_.scenario, active(), fontFor(active(), title.face), title.bold);
    soldierAtlas_.load(root_ / "assets");
    figures_.load(root_ / "assets");
    mingFlags_.load(root_ / "assets");
    mapView_.load(root_ / "assets");
    for (const UnitType &type : data_.defs.types) {
        const std::filesystem::path portrait = root_ / "assets" / "textures" / "portraits" / (type.id + ".png");
        std::error_code missing;
        if (std::filesystem::exists(portrait, missing)) {
            portraits_[type.id] = &resources_.texture(portrait);
        }
    }
    if (!options.script.empty()) {
        window_.loadScript(options.script);
    }
    if (!options.film.empty()) {
        window_.film(options.film, kFilmStep);
    }
#ifdef TQ_DEV_TOOLS
    dev_.attach(window_.native());
    window_.setEventHook([this](const sf::Event &event) { return dev_.handle(window_.native(), event); });
#endif
}

void App::setLanguage(const std::string &language) {
    if (language == language_) {
        return;
    }
    language_ = language;
    window_.setTitle(utf8(active().text("game.title")));
    // Place names on the base map are baked into its texture, so the map is drawn again in the new language. Log
    // entries already written keep the language they were written in.
    const TextStyle title = textStyle(active().language, TextRole::Title);
    mapView_.build(data_.scenario, active(), fontFor(active(), title.face), title.bold);
    saveSettings();
}

// Scripted runs never touch the player's settings file.
void App::saveSettings() const {
    if (window_.scripted()) {
        return;
    }
    SaveData saved;
    saved.language = language_;
    saved.volume = audio_.masterVolume();
    saved.speed = speed_;
    saved.reducedMotion = reducedMotion_;
    saved.difficulty = savedDifficulty_;
    saved.save(settingsFile_);
}

const StringTable &App::active() const {
    if (language_ == "en") {
        return en_;
    }
    return data_.zhHant;
}

const sf::Font &App::fontFor(const StringTable &table, FontFace face) {
    const std::string &file = face == FontFace::Brush ? table.fontBrush : table.fontBody;
    return resources_.font(root_ / "assets" / "fonts" / file);
}

void App::stepSim() {
    if (!battle_ || battle_->isOver()) {
        return;
    }
    while (replayCursor_ < replay_.size() && replay_[replayCursor_].tick == battle_->tick() + 1) {
        if (std::optional<Command> issued = resolveCommand(*battle_, data_.defs, replay_[replayCursor_])) {
            battle_->submit(std::move(*issued));
#ifdef TQ_DEV_TOOLS
            recorded_.push_back(replay_[replayCursor_]);
#endif
        }
        replayCursor_ += 1;
    }
    battle_->step();
    const std::vector<Event> events = battle_->drainEvents();
    for (const Event &event : events) {
        if (event.type == Event::Type::Impact) {
            mapView_.addScar(event.pos, event.value);
        }
    }
    soldiers_.tick(*battle_, events);
    poses_.clear();
    soldiers_.layout(*battle_, 1.f, poses_);
    combatFx_.onTick(soldiers_, poses_, data_.scenario.map);
    const std::vector<Event> known = shownEvents(*battle_, events);
    noteEvents(orders_, *battle_, known);
    hud_.note(*battle_, active(), known);
    effects_.onEvents(*battle_, active(), known, reducedMotion_, nearBlend(camera_.zoom()), assaultPoint());
    for (const Event &event : known) {
        playEventAudio(audio_, event);
    }
    soundscape_.onTick(listener(), soldiers_, poses_);
}

// The ear is at the middle of the view: near the fighting when zoomed in, above the whole field when not.
Listener App::listener() const {
    const ScreenRect field = battlefieldRect();
    const MapDef &map = data_.scenario.map;
    const MapCamera camera = mapCamera(field, map.width, map.height, camera_.zoom());
    Listener ear;
    ear.centre = {(field.x + field.w * 0.5f - camera.originX) / camera.scale,
                  (field.y + field.h * 0.5f - camera.originY) / camera.scale};
    ear.halfWidth = field.w * 0.5f / camera.scale;
    ear.zoom = camera_.zoom().level;
    return ear;
}

void App::queueSfx() {
    cues_.push_back({soundTime_, "thud", false});
    cues_.push_back({soundTime_ + 0.50f, "crack", false});
    cues_.push_back({soundTime_ + 0.70f, "drum", false});
    cues_.push_back({soundTime_ + 2.30f, "rout", false});
}

void App::playDue() {
    for (Cue &cue : cues_) {
        if (!cue.played && soundTime_ >= cue.time) {
            audio_.play(cue.name);
            cue.played = true;
        }
    }
}

bool App::frozen() const {
    if (perf_ || !freezeAt_ || !battle_) {
        return false;
    }
    return battle_->tick() >= *freezeAt_;
}

std::optional<Vec2> App::assaultPoint() const {
    if (!battle_ || !data_.scenario.flow.enabled) {
        return std::nullopt;
    }
    const std::optional<UnitId> id = battle_->sceneUnit(data_.scenario.flow.phase3.grandAssault.general);
    if (!id) {
        return std::nullopt;
    }
    const Unit &unit = battle_->unit(*id);
    if (unit.state != UnitState::Steady && unit.state != UnitState::Wavering) {
        return std::nullopt;
    }
    return unit.pos;
}

void App::drawFrame() {
    window_.setViewShake(effects_.shakePixels());
    window_.setZoom(camera_.zoom());
    window_.beginWorld();
    const bool exitOpen = battle_ && battle_->exitOpen();
    mapView_.draw(window_, soundTime_, exitOpen, nearBlend(camera_.zoom()));
    if (!battle_) {
        return;
    }
    const TextStyle body = textStyle(active().language, TextRole::Body);
    window_.beginMap();
    const TextStyle floater = textStyle(active().language, TextRole::Floater);
    const float alpha = std::clamp(accumulator_, 0.f, 1.f);
    const float blend = nearBlend(camera_.zoom());
    fog_.draw(window_.target(), sf::Transform::Identity);
    unitView_.draw(
        window_, *battle_, fontFor(active(), body.face), soundTime_, alpha, orders_,
        [&] {
            if (blend > 0.f) {
                soldierView_.draw(window_.target(), *battle_, soldiers_, combatFx_, figures_, soldierAtlas_, mingFlags_,
                                  alpha, animTime_, blend);
            }
            effects_.drawDust(window_.target());
        },
        [&] {
            // In the near view the floating text shrinks a little so it covers fewer soldiers.
            effects_.drawAir(window_.target(), fontFor(active(), floater.face), floater.bold, window_.pixelsPerMeter(),
                             1.f - 0.25f * blend, window_.pixelMap().scale);
        },
        blend, window_.isKeyDown(sf::Keyboard::Key::LAlt));
#ifdef TQ_DEV_TOOLS
    window_.beginMap();
    dev_.drawOverlay(window_.target(), *battle_, data_.defs, alpha);
#endif
    if (!battleOverlay(*battle_, running_)) {
        window_.beginUi();
        minimap_.draw(window_.target(), *battle_, camera_.zoom(), alpha,
                      [this](sf::RenderTarget &target, const sf::Transform &place) {
                          mapView_.drawPlan(target, place);
                          fog_.draw(target, place);
                      });
    }
    window_.beginPixels();
    const Window::PixelMap pixels = window_.pixelMap();
    const TextStyle title = textStyle(active().language, TextRole::Title);
    HudFrame frame;
    frame.battle = &*battle_;
    frame.orders = &orders_;
    frame.strings = &active();
    frame.body = &fontFor(active(), FontFace::Body);
    frame.title = &fontFor(active(), title.face);
    frame.titleBold = title.bold;
    frame.startClock = data_.scenario.startClock;
    frame.alpha = std::clamp(accumulator_, 0.f, 1.f);
    frame.wallTime = soundTime_;
    frame.running = running_;
    frame.muted = audio_.muted();
    frame.reducedMotion = reducedMotion_;
    frame.speed = speed_;
    frame.speeds = &data_.config.playerSpeeds;
    frame.originX = pixels.originX;
    frame.originY = pixels.originY;
    frame.scale = pixels.scale;
    std::vector<LanguageChoice> languages;
    for (const StringTable *table : {&data_.zhHant, &en_}) {
        languages.push_back({table->language, table->text("lang.self"), &fontFor(*table, FontFace::Body), false});
    }
    frame.languages = &languages;
    frame.language = language_;
    frame.portraits = &portraits_;
    frame.soldierAtlas = &soldierAtlas_.texture();
    frame.battleNumber = seed_;
    frame.numberLocked = replaying_;
    frame.difficulties = &data_.scenario.difficulties;
    frame.difficulty = difficulty_;
    if (numberEntry_.active()) {
        frame.numberTyped = numberEntry_.digits();
    }
    hud_.draw(window_.target(), frame);
}

void App::issue(Command command) {
    if (!battle_ || command.units.empty()) {
        return;
    }
    if (command.type == Command::Type::Move || command.type == Command::Type::Spawn) {
        effects_.marker(command.point, false);
    } else if (command.type == Command::Type::Attack && command.target < battle_->units().size()) {
        effects_.marker(battle_->unit(command.target).pos, true);
    }
    if (window_.scripted()) {
        std::cout << commandText(command) << '\n';
    }
#ifdef TQ_DEV_TOOLS
    ReplayCommand recorded = recordCommand(*battle_, data_.defs, command);
    recorded.tick = battle_->tick() + 1;
    recorded_.push_back(std::move(recorded));
#endif
    battle_->submit(std::move(command));
}

void App::applyHud(HudAction action) {
    if (!battle_) {
        return;
    }
    const std::vector<float> &speeds = data_.config.playerSpeeds;
    if (action == HudAction::EditNumber) {
        numberEntry_.open();
        return;
    }
    if (action == HudAction::NewBattle) {
        playNumber(drawBattleNumber(numbers_, seed_));
        return;
    }
    commitNumber();
    if (action == HudAction::Difficulty0 || action == HudAction::Difficulty1 || action == HudAction::Difficulty2) {
        const std::size_t index = action == HudAction::Difficulty0 ? 0 : action == HudAction::Difficulty1 ? 1 : 2;
        const std::vector<DifficultyDef> &levels = writtenScenario_.difficulties;
        if (index < levels.size() && useDifficulty(levels[index].id)) {
            savedDifficulty_ = difficulty_;
            saveSettings();
            restart();
        }
        return;
    }
    if (action == HudAction::ToggleRun) {
        toggleRunning(running_, *battle_);
        return;
    }
    if (action == HudAction::ToggleSound) {
        audio_.setMuted(!audio_.muted());
        return;
    }
    if (action == HudAction::Restart) {
        restart();
        return;
    }
    if (action == HudAction::ToggleSettings) {
        hud_.toggleSettings();
        return;
    }
    if (action == HudAction::Language0 || action == HudAction::Language1 || action == HudAction::Language2) {
        const StringTable *tables[] = {&data_.zhHant, &en_};
        if (action == HudAction::Language2) {
            return;
        }
        setLanguage(tables[action == HudAction::Language0 ? 0 : 1]->language);
        return;
    }
    if (action == HudAction::ToggleReducedMotion) {
        reducedMotion_ = !reducedMotion_;
        saveSettings();
        return;
    }
    if (action >= HudAction::Speed0 && action <= HudAction::Speed3) {
        const std::size_t index = static_cast<std::size_t>(action) - static_cast<std::size_t>(HudAction::Speed0);
        if (index < speeds.size()) {
            speed_ = speeds[index];
        }
        return;
    }
    if (action == HudAction::ConfirmAttack) {
        for (Command command : confirmPending(orders_, *battle_)) {
            issue(std::move(command));
        }
        return;
    }
    OrderKey key = OrderKey::Cancel;
    if (action == HudAction::Hold) {
        key = OrderKey::Hold;
    } else if (action == HudAction::Retreat) {
        key = OrderKey::Retreat;
    } else if (action == HudAction::Split) {
        key = OrderKey::Split;
    } else if (action == HudAction::Join) {
        key = OrderKey::Join;
    } else if (action == HudAction::Tactic) {
        key = OrderKey::Tactic;
    }
    OrderEffect effect = applyKey(orders_, *battle_, key, speeds);
    for (Command &command : effect.commands) {
        issue(std::move(command));
    }
}

bool App::useDifficulty(const std::string &id) {
    const DifficultyDef *level = findDifficulty(writtenScenario_, id);
    if (level == nullptr && id != kNormalDifficulty) {
        return false;
    }
    data_.defs = writtenDefs_;
    data_.scenario = writtenScenario_;
    if (level != nullptr) {
        applyDifficulty(data_.defs, data_.scenario, *level);
    }
    difficulty_ = id;
    return true;
}

void App::playNumber(std::uint64_t number) {
    seed_ = number;
    restart();
}

// Takes the typed number, if any. Every way of leaving the entry except Esc and drawing a new number ends here.
void App::commitNumber() {
    if (!numberEntry_.active()) {
        return;
    }
    numberEntry_.close();
    const std::optional<std::uint64_t> typed = numberEntry_.value();
    if (typed && *typed != seed_) {
        playNumber(*typed);
    }
}

// Returns true when the key belongs to the number being typed. Any key it does not know ends the typing and then does
// what it always does, so Space begins the battle that was typed.
bool App::typeNumber(const KeyPress &press) {
    if (!numberEntry_.active()) {
        return false;
    }
    if (numberEntry_.type(press.key)) {
        return true;
    }
    if (press.key == sf::Keyboard::Key::Escape) {
        numberEntry_.close();
        return true;
    }
    commitNumber();
    return press.key == sf::Keyboard::Key::Enter;
}

void App::restart() {
    BattleOptions options;
    options.aiEnabled = aiEnabled_;
    battle_.emplace(data_.defs, data_.scenario, seed_, options);
    orders_ = {};
    numberEntry_.close();
    soldiers_.reset();
    combatFx_.clear();
    soundscape_.reset();
    hud_.reset();
    effects_.clear();
    accumulator_ = 0.f;
    running_ = false;
    replayCursor_ = 0;
    camera_.reset();
    camera_.setZoom(startZoom(data_, startView_));
#ifdef TQ_DEV_TOOLS
    recorded_.clear();
#endif
    minimap_.reset();
    fog_.reset();
    mapView_.clearScars();
}

void App::handleInput() {
    if (!battle_) {
        return;
    }
    const float alpha = std::clamp(accumulator_, 0.f, 1.f);
    const float mapW = data_.scenario.map.width;
    const float mapH = data_.scenario.map.height;
    // In the near view, clicking any soldier picks its unit.
    const float blend = nearBlend(camera_.zoom());
    orders_.soldierPick = [this, blend, alpha](Vec2 world) {
        return blend > 0.f ? soldiers_.pick(*battle_, world, kSoldierPickRadius, alpha) : kNoUnit;
    };
    for (const PointerSample &sample : window_.takePointers()) {
        if (sample.type == PointerSample::Type::Wheel) {
            camera_.handle(sample, mapW, mapH);
            continue;
        }
        const Hud::Input input = hud_.handle(sample);
        if (input.action != HudAction::None) {
            applyHud(input.action);
        }
        if (input.consumed) {
            continue;
        }
        if (!battleOverlay(*battle_, running_)) {
            Zoom moved = camera_.zoom();
            if (minimap_.handle(sample, moved, mapW, mapH)) {
                camera_.setZoom(moved);
                continue;
            }
        }
        const CameraControl::Result view = camera_.handle(sample, mapW, mapH);
        if (view.startedPan) {
            orders_.pressing = false;
            orders_.box = false;
        }
        if (view.consumed) {
            continue;
        }
        for (Command command : applyPointer(orders_, *battle_, sample, mapW, mapH, alpha, camera_.zoom())) {
            issue(std::move(command));
        }
    }
    for (const KeyPress &press : window_.pressedKeys()) {
        if (typeNumber(press)) {
            continue;
        }
        if (press.key == sf::Keyboard::Key::Home) {
            camera_.reset();
            continue;
        }
        const std::optional<OrderKey> order = orderKeyFromKeyboard(press);
        if (!order) {
            continue;
        }
        OrderEffect effect = applyKey(orders_, *battle_, *order, data_.config.playerSpeeds);
        if (effect.toggleRun) {
            toggleRunning(running_, *battle_);
        }
        if (effect.speed) {
            speed_ = *effect.speed;
        }
        for (Command &command : effect.commands) {
            issue(std::move(command));
        }
    }
}

// Keyboard panning is presentation only: real time, never in replays, and blocked while a card or overlay is open.
void App::panCamera(float realSeconds) {
    if (!battle_ || hud_.settingsOpen() || battleOverlay(*battle_, running_)) {
        return;
    }
    const PanKeys keys = panKeys(window_.heldKeys());
    camera_.setZoom(keyPan(camera_.zoom(), keys, realSeconds, data_.scenario.map.width, data_.scenario.map.height));
}

#ifdef TQ_DEV_TOOLS
void App::applyDev(dev::DevRequests requests) {
    if (!battle_) {
        return;
    }
    if (requests.stepTick && !battle_->isOver()) {
        stepSim();
    }
    for (Command &command : requests.commands) {
        issue(std::move(command));
    }
    if (requests.save) {
        Replay replay;
        replay.build = buildId();
        replay.scenario = data_.scenario.id;
        replay.seed = seed_;
        replay.ai = aiEnabled_;
        replay.difficulty = difficulty_;
        replay.commands = recorded_;
        try {
            saveReplay(*requests.save, replay);
            dev_.setStatus("saved " + std::to_string(replay.commands.size()) + " commands to " +
                           requests.save->string());
        } catch (const std::exception &error) {
            dev_.setStatus(error.what());
        }
    }
    if (requests.load) {
        try {
            Replay replay = loadReplay(*requests.load);
            if (replay.scenario != data_.scenario.id) {
                dev_.setStatus("replay is for scenario " + replay.scenario + ", not " + data_.scenario.id);
                return;
            }
            if (!useDifficulty(replay.difficulty)) {
                dev_.setStatus("unknown difficulty " + replay.difficulty);
                return;
            }
            seed_ = replay.seed;
            aiEnabled_ = replay.ai;
            replaying_ = true;
            replay_ = std::move(replay.commands);
            std::stable_sort(replay_.begin(), replay_.end(), [](const ReplayCommand &left, const ReplayCommand &right) {
                return left.tick < right.tick;
            });
            restart();
            dev_.setStatus("loaded " + std::to_string(replay_.size()) + " commands, seed " + std::to_string(seed_) +
                           "; press Space to run");
        } catch (const std::exception &error) {
            dev_.setStatus(error.what());
        }
    }
}
#endif

void App::reportPerf(std::vector<float> samples) {
    PerfSetting setting;
    setting.version = gameVersion();
    setting.graphics = window_.graphics();
    setting.width = window_.pixelSize().x;
    setting.height = window_.pixelSize().y;
    setting.scenario = data_.scenario.id;
    setting.view = startView_ == StartView::Opening ? "opening" : "overview";
    const std::string report = perfReport(perfStats(std::move(samples)), setting);
    std::cout << report;
    // Also beside settings.txt, so a player can send the file.
    std::ofstream(settingsFile_.parent_path() / "perf.txt") << report;
}

void App::run() {
    if (perf_) {
        window_.unlimitedFrameRate();
        speed_ = kPerfSpeed;
        running_ = true;
    }
    sf::Clock frameClock;
    std::vector<float> samples;
    bool frameOpen = false;
    while (window_.isOpen()) {
        const float clocked = frameClock.restart().asSeconds();
        const float raw = window_.filming() ? kFilmStep : clocked;
        if (perf_ && frameOpen) {
            samples.push_back(raw * 1000.f);
        }
        frameOpen = true;
        const float frame = std::min(raw, 0.25f);
        window_.poll();
#ifdef TQ_DEV_TOOLS
        dev_.begin(window_.native(), raw);
        if (window_.wasKeyPressed(sf::Keyboard::Key::F1)) {
            dev_.toggle();
        }
        if (window_.wasKeyPressed(sf::Keyboard::Key::F2)) {
            dev_.nextTab();
        }
        sf::Clock simClock;
#endif
        handleInput();
        panCamera(frame);
        if (window_.wasKeyPressed(sf::Keyboard::Key::F6)) {
            queueSfx();
        }
        soundTime_ += frame;
        playDue();
        const bool simHold = !battle_ || !running_ || battle_->isOver() || frozen();
        const bool hitStop = !simHold && effects_.blocking();
        if (!simHold) {
            if (hitStop) {
                effects_.advanceHitStop(frame);
            } else {
                accumulator_ += frame * data_.config.timeScale / kTickSeconds * speed_;
                for (int n = 0; accumulator_ >= 1.f && n < data_.config.maxTicksPerFrame; ++n) {
                    if (frozen()) {
                        break;
                    }
                    stepSim();
                    accumulator_ -= 1.f;
                }
            }
        }
        const float fxDt = effectSeconds(frame, speed_, data_.config.timeScale, simHold || hitStop);
        animTime_ += fxDt;
        if (battle_) {
            fog_.update(*battle_, frame);
        }
        effects_.update(fxDt, frame);
        combatFx_.update(fxDt);
        soundscape_.update(audio_, frame, simHold);
#ifdef TQ_DEV_TOOLS
        const float simMs = simClock.getElapsedTime().asSeconds() * 1000.f;
        sf::Clock drawClock;
#endif
        window_.beginDraw();
        drawFrame();
#ifdef TQ_DEV_TOOLS
        dev_.noteTimes(simMs, drawClock.getElapsedTime().asSeconds() * 1000.f);
        dev::DevView view;
        view.battle = battle_ ? &*battle_ : nullptr;
        view.defs = &data_.defs;
        if (!orders_.selected.empty()) {
            view.selected = orders_.selected.front();
        }
        view.running = running_;
        view.recorded = recorded_.size();
        view.soldiers = &soldierTuning_;
        dev::DevRequests requests = dev_.build(view);
        window_.beginPixels();
        dev_.render(window_.native());
        applyDev(std::move(requests));
        soldiers_.setTuning(soldierTuning_);
#endif
        window_.endDraw();
        if (perf_ && battle_ && battle_->isOver()) {
            samples.push_back(frameClock.restart().asSeconds() * 1000.f);
            reportPerf(std::move(samples));
            window_.close();
        }
    }
}

} // namespace tq
