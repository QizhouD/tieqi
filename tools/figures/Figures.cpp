#include "Figures.h"

#include <initializer_list>
#include <optional>

namespace figures {
namespace {

using tq::Clip;
using tq::Figure;

V rgb(int hex) {
    return {static_cast<float>((hex >> 16) & 255) / 255.f, static_cast<float>((hex >> 8) & 255) / 255.f,
            static_cast<float>(hex & 255) / 255.f};
}

enum class Head : std::uint8_t { Plumed, FurHat, Jingasa, Kabuto, Crested };
enum class Weapon : std::uint8_t { None, Sabre, HandGun, Spear, Matchlock, Katana };

struct Look {
    int skin = 0;
    int coat = 0;   // cloth under the armour, sleeves and skirts
    int armour = 0; // body armour
    int plate = 0;  // shoulder and thigh guards
    int helmet = 0;
    int trim = 0;
    int pants = 0;
    int boots = 0;
    int steel = 0;
    int wood = 0;
    int plume = 0;
    int cape = -1;
    Head head = Head::Jingasa;
    bool heavy = false;
    bool sashimono = false;
    int banner = 0;
};

struct HorseLook {
    int coat = 0;
    int mane = 0;
    int sock = 0;
    int hoof = 0;
    int cloth = 0;
    int trim = 0;
    int leather = 0;
    bool barded = false;
    int bard = 0;
};

Look lookOf(Model &m, Figure figure) {
    Look k;
    k.skin = m.material(rgb(0xc99a74));
    k.steel = m.material(rgb(0xcfd3d4), Pattern::Metal, {}, 0.9f);
    k.wood = m.material(rgb(0x7a4f2c), Pattern::Wood);
    switch (figure) {
    case Figure::MingGuard:
    case Figure::MingThrown:
        k.coat = m.material(rgb(0xa92a1e), Pattern::Cloth);
        k.armour = m.material(rgb(0xb8321f), Pattern::Rivets, rgb(0xf0c860));
        k.plate = m.material(rgb(0xa9adb0), Pattern::Lames, rgb(0x3a2a22), 0.35f);
        k.helmet = m.material(rgb(0xc4c6c4), Pattern::Metal, {}, 0.9f);
        k.trim = m.material(rgb(0xdfae45), Pattern::Metal, {}, 0.6f);
        k.pants = m.material(rgb(0x5a2a22), Pattern::Cloth);
        k.boots = m.material(rgb(0x2b211c));
        k.plume = m.material(rgb(0xd8301c), Pattern::Fur);
        k.head = Head::Plumed;
        k.heavy = true;
        break;
    case Figure::MingRider:
        k.coat = m.material(rgb(0x9a5a2a), Pattern::Cloth);
        k.armour = m.material(rgb(0x8c3a24), Pattern::Rivets, rgb(0xcfae7a));
        k.plate = m.material(rgb(0x7a4a2c), Pattern::Lames, rgb(0x33211a));
        k.helmet = m.material(rgb(0x8e6a48), Pattern::Fur);
        k.trim = m.material(rgb(0xb8452a), Pattern::Cloth);
        k.pants = m.material(rgb(0x4d3b2c), Pattern::Cloth);
        k.boots = m.material(rgb(0x2b211c));
        k.plume = m.material(rgb(0xd0402a), Pattern::Fur);
        k.head = Head::FurHat;
        break;
    case Figure::MingGeneral:
        k.coat = m.material(rgb(0xb02318), Pattern::Cloth);
        k.armour = m.material(rgb(0xe0b24a), Pattern::Lames, rgb(0x6b3a18), 0.7f);
        k.plate = m.material(rgb(0xe6bd58), Pattern::Lames, rgb(0x6b3a18), 0.7f);
        k.helmet = m.material(rgb(0xf0cc6a), Pattern::Metal, {}, 1.f);
        k.trim = m.material(rgb(0xf5dc90), Pattern::Metal, {}, 0.7f);
        k.pants = m.material(rgb(0x5a1c18), Pattern::Cloth);
        k.boots = m.material(rgb(0x2b211c));
        k.plume = m.material(rgb(0xe0301c), Pattern::Fur);
        k.cape = m.material(rgb(0xc22a1c), Pattern::Cloth);
        k.head = Head::Plumed;
        k.heavy = true;
        break;
    case Figure::JpSpear:
    case Figure::JpGun: {
        const bool gun = figure == Figure::JpGun;
        k.coat = m.material(gun ? rgb(0x46587a) : rgb(0x37507c), Pattern::Cloth);
        k.armour = m.material(gun ? rgb(0x3f3a3c) : rgb(0x2b2f3a), Pattern::Lames, rgb(0x8f98ad), 0.3f);
        k.plate = m.material(rgb(0x2e3340), Pattern::Lames, rgb(0x7d88a5), 0.2f);
        k.helmet = m.material(gun ? rgb(0x4a3a30) : rgb(0x2a2b30), Pattern::Metal, {}, 0.55f);
        k.trim = m.material(rgb(0xe6dcc2), Pattern::Cloth);
        k.pants = m.material(gun ? rgb(0x5a6478) : rgb(0x3f4a62), Pattern::Cloth);
        k.boots = m.material(rgb(0x9c8a68), Pattern::Cloth);
        k.plume = k.trim;
        k.head = Head::Jingasa;
        break;
    }
    case Figure::JpSamurai:
        k.coat = m.material(rgb(0x2f4470), Pattern::Cloth);
        k.armour = m.material(rgb(0x33487c), Pattern::Lames, rgb(0x14161e), 0.45f);
        k.plate = m.material(rgb(0x3c5490), Pattern::Lames, rgb(0x14161e), 0.45f);
        k.helmet = m.material(rgb(0x24262e), Pattern::Metal, {}, 0.9f);
        k.trim = m.material(rgb(0xe2b850), Pattern::Metal, {}, 0.7f);
        k.pants = m.material(rgb(0x6b6f80), Pattern::Cloth);
        k.boots = m.material(rgb(0x2a2a32));
        k.plume = k.trim;
        k.head = Head::Kabuto;
        k.heavy = true;
        k.sashimono = true;
        k.banner = m.material(rgb(0xece3cc), Pattern::Cloth);
        break;
    case Figure::JpGeneral:
        k.coat = m.material(rgb(0xe8dfc8), Pattern::Cloth);
        k.armour = m.material(rgb(0x20222a), Pattern::Lames, rgb(0xc9a24a), 0.6f);
        k.plate = m.material(rgb(0x2a2d38), Pattern::Lames, rgb(0xc9a24a), 0.6f);
        k.helmet = m.material(rgb(0x1c1d22), Pattern::Metal, {}, 1.f);
        k.trim = m.material(rgb(0xf0c95c), Pattern::Metal, {}, 0.9f);
        k.pants = m.material(rgb(0x39425a), Pattern::Cloth);
        k.boots = m.material(rgb(0x2a2a32));
        k.plume = k.trim;
        k.cape = m.material(rgb(0xe8dfc8), Pattern::Cloth);
        k.head = Head::Crested;
        k.heavy = true;
        break;
    case Figure::Horse:
        break;
    }
    return k;
}

HorseLook horseOf(Model &m, Figure figure) {
    HorseLook h;
    int coat = 0x8a5530;
    int mane = 0x2a1c16;
    int cloth = 0xa22a1e;
    switch (figure) {
    case Figure::MingRider:
        coat = 0x5d3a26;
        mane = 0x1c1412;
        cloth = 0x6b4a2c;
        break;
    case Figure::MingGeneral:
        coat = 0xe4ddd0;
        mane = 0xb9ae9c;
        cloth = 0xb02318;
        break;
    case Figure::JpGeneral:
        coat = 0x34292a;
        mane = 0x15110f;
        cloth = 0x33487c;
        break;
    default:
        break;
    }
    h.coat = m.material(rgb(coat), Pattern::Fur);
    h.mane = m.material(rgb(mane), Pattern::Fur);
    h.sock = m.material(figure == Figure::MingGeneral ? rgb(0xcfc6b6) : rgb(coat) * 0.62f, Pattern::Fur);
    h.hoof = m.material(rgb(0x2a2320));
    h.cloth = m.material(rgb(cloth), Pattern::Cloth);
    h.trim = m.material(figure == Figure::MingRider ? rgb(0xa8412a) : rgb(0xdfae45), Pattern::Cloth);
    h.leather = m.material(rgb(0x4a2c1c));
    h.barded = figure == Figure::MingGuard || figure == Figure::MingGeneral || figure == Figure::JpGeneral;
    h.bard = m.material(figure == Figure::MingGuard     ? rgb(0x9c2a1e)
                        : figure == Figure::MingGeneral ? rgb(0xcf9f3e)
                                                        : rgb(0x2a2d38),
                        Pattern::Lames, figure == Figure::MingGuard ? rgb(0xe0b050) : rgb(0x5a2a18), 0.3f);
    return h;
}

// Elbow or knee between two joints, bent toward the pole.
V joint(V from, V to, float upper, float lower, V pole) {
    const V d = to - from;
    const float reach = std::clamp(len(d), 0.02f, upper + lower - 1e-3f);
    const V axis = unit(d);
    const float along = (upper * upper - lower * lower + reach * reach) / (2.f * reach);
    const float off = std::sqrt(std::max(0.f, upper * upper - along * along));
    const V side = unit(pole - axis * dot(pole, axis), {0.f, 0.f, 1.f});
    return from + axis * along + side * off;
}

// A pose of the man. Feet and pelvis are in figure space; hands are relative to the chest in the body's own axes.
struct Pose {
    V pelvis{0.f, 0.f, 0.86f};
    float lean = 0.05f;
    float side = 0.f;
    float twist = 0.f;
    float nod = 0.f;
    float look = 0.f;
    V right{0.22f, 0.22f, -0.35f};
    V left{0.22f, -0.22f, -0.35f};
    V footR{0.f, 0.12f, 0.05f};
    V footL{0.f, -0.12f, 0.05f};
    // Weapon direction in the body's axes; the left hand holds the weapon grip metres up the shaft when grip > 0.
    V aim{0.f, 0.f, 1.f};
    float grip = 0.f;
    // The whole man tipping over around a point on the ground.
    float tip = 0.f;
    float roll = 0.f;
    float yaw = 0.f;
    V shift{};
};

Pose blend(const Pose &a, const Pose &b, float t) {
    Pose p;
    p.pelvis = mix(a.pelvis, b.pelvis, t);
    p.lean = mix(a.lean, b.lean, t);
    p.side = mix(a.side, b.side, t);
    p.twist = mix(a.twist, b.twist, t);
    p.nod = mix(a.nod, b.nod, t);
    p.look = mix(a.look, b.look, t);
    p.right = mix(a.right, b.right, t);
    p.left = mix(a.left, b.left, t);
    p.footR = mix(a.footR, b.footR, t);
    p.footL = mix(a.footL, b.footL, t);
    p.aim = unit(mix(a.aim, b.aim, t), a.aim);
    p.grip = mix(a.grip, b.grip, t);
    p.tip = mix(a.tip, b.tip, t);
    p.roll = mix(a.roll, b.roll, t);
    p.yaw = mix(a.yaw, b.yaw, t);
    p.shift = mix(a.shift, b.shift, t);
    return p;
}

struct Key {
    float at = 0.f;
    Pose pose;
};

Pose keyed(std::initializer_list<Key> keys, float t) {
    const Key *last = keys.begin();
    for (const Key &key : keys) {
        if (t <= key.at) {
            const float span = key.at - last->at;
            return span > 1e-5f ? blend(last->pose, key.pose, smooth((t - last->at) / span)) : key.pose;
        }
        last = &key;
    }
    return last->pose;
}

void weapon(Model &m, const Look &k, Weapon kind, V hand, V dir, V edge) {
    const int g = m.group();
    const V d = unit(dir);
    switch (kind) {
    case Weapon::None:
        return;
    case Weapon::Sabre:
    case Weapon::Katana: {
        const float length = kind == Weapon::Katana ? 0.98f : 0.92f;
        const V back = unit(edge - d * dot(edge, d), {0.f, 0.f, 1.f});
        m.cone(hand - d * 0.13f, hand + d * 0.1f, 0.024f, 0.024f, k.wood, g);
        m.ball({hand + d * 0.11f}, {0.05f, 0.05f, 0.05f}, k.trim, g);
        const int blade = m.group();
        V from = hand + d * 0.12f;
        for (int i = 1; i <= 4; ++i) {
            const float u = static_cast<float>(i) / 4.f;
            const V to = hand + d * (0.12f + length * u) - back * (0.13f * u * u);
            m.cone(from, to, 0.03f, i == 4 ? 0.01f : 0.028f, k.steel, blade);
            from = to;
        }
        return;
    }
    case Weapon::HandGun: {
        // Three-eyed gun: three short barrels banded on a pole, a club once it is empty.
        m.cone(hand - d * 0.42f, hand + d * 0.42f, 0.026f, 0.028f, k.wood, g);
        const V a = unit(cross(d, {0.f, 0.f, 1.f}), {0.f, 1.f, 0.f});
        const V b = cross(d, a);
        const int barrels = m.group();
        for (int i = 0; i < 3; ++i) {
            const float q = static_cast<float>(i) * 2.f * kPi / 3.f;
            const V off = a * (std::cos(q) * 0.036f) + b * (std::sin(q) * 0.036f);
            m.cone(hand + d * 0.4f + off, hand + d * 0.86f + off, 0.035f, 0.035f, k.steel, barrels);
        }
        m.cone(hand + d * 0.52f, hand + d * 0.56f, 0.085f, 0.085f, k.trim, m.group());
        return;
    }
    case Weapon::Spear: {
        m.cone(hand - d * 1.1f, hand + d * 1.85f, 0.024f, 0.021f, k.wood, g);
        const int tip = m.group();
        m.cone(hand + d * 1.82f, hand + d * 1.95f, 0.034f, 0.036f, k.steel, tip);
        m.cone(hand + d * 1.95f, hand + d * 2.2f, 0.036f, 0.008f, k.steel, tip);
        return;
    }
    case Weapon::Matchlock: {
        const V down = unit(V{0.f, 0.f, -1.f} - d * dot(V{0.f, 0.f, -1.f}, d), {1.f, 0.f, 0.f});
        m.cone(hand - d * 0.24f + down * 0.06f, hand + d * 0.1f, 0.05f, 0.036f, k.wood, g);
        m.cone(hand + d * 0.1f, hand + d * 0.85f, 0.036f, 0.028f, k.wood, g);
        m.cone(hand + d * 0.0f - down * 0.035f, hand + d * 1.02f - down * 0.03f, 0.024f, 0.022f, k.steel, m.group());
        return;
    }
    }
}

void helmet(Model &m, const Look &k, const Frame &head) {
    const int g = m.group();
    switch (k.head) {
    case Head::Plumed: {
        m.ball({head.at({0.f, 0.f, 0.05f}), head.f, head.r, head.u}, {0.15f, 0.145f, 0.13f}, k.helmet, g);
        m.cone(head.at({0.f, 0.f, 0.12f}), head.at({0.f, 0.f, 0.29f}), 0.085f, 0.014f, k.helmet, g);
        m.ball({head.at({0.f, 0.f, 0.025f}), head.f, head.r, head.u}, {0.172f, 0.165f, 0.03f}, k.trim, m.group());
        const int guard = m.group();
        m.box({head.at({-0.11f, 0.f, -0.08f}), head.f, head.r, head.u}, {0.045f, 0.14f, 0.1f}, 0.03f, k.plate, guard);
        m.box({head.at({-0.01f, 0.135f, -0.07f}), head.f, head.r, head.u}, {0.09f, 0.025f, 0.085f}, 0.02f, k.plate,
              guard);
        m.box({head.at({-0.01f, -0.135f, -0.07f}), head.f, head.r, head.u}, {0.09f, 0.025f, 0.085f}, 0.02f, k.plate,
              guard);
        const int plume = m.group();
        m.cone(head.at({0.f, 0.f, 0.3f}), head.at({-0.05f, 0.f, 0.43f}), 0.035f, 0.055f, k.plume, plume);
        m.cone(head.at({-0.05f, 0.f, 0.43f}), head.at({-0.2f, 0.f, 0.4f}), 0.055f, 0.022f, k.plume, plume);
        break;
    }
    case Head::FurHat: {
        m.ball({head.at({0.f, 0.f, 0.03f}), head.f, head.r, head.u}, {0.17f, 0.165f, 0.075f}, k.helmet, g);
        m.ball({head.at({0.f, 0.f, 0.1f}), head.f, head.r, head.u}, {0.13f, 0.13f, 0.1f}, k.trim, m.group());
        const int tail = m.group();
        m.cone(head.at({-0.02f, 0.f, 0.19f}), head.at({-0.1f, 0.f, 0.22f}), 0.03f, 0.035f, k.plume, tail);
        m.cone(head.at({-0.1f, 0.f, 0.22f}), head.at({-0.24f, 0.f, 0.08f}), 0.035f, 0.016f, k.plume, tail);
        m.box({head.at({-0.1f, 0.f, -0.06f}), head.f, head.r, head.u}, {0.05f, 0.13f, 0.08f}, 0.03f, k.helmet, g);
        break;
    }
    case Head::Jingasa: {
        // A shallow lacquered cone, wide brim.
        for (int i = 0; i < 4; ++i) {
            const float u = static_cast<float>(i) / 3.f;
            const float r = mix(0.255f, 0.06f, u);
            m.ball({head.at({0.f, 0.f, 0.06f + 0.115f * u}), head.f, head.r, head.u}, {r, r, 0.045f}, k.helmet, g);
        }
        m.ball({head.at({0.2f, 0.f, 0.1f}), head.f, head.r, head.u}, {0.03f, 0.045f, 0.035f}, k.trim, m.group());
        break;
    }
    case Head::Kabuto:
    case Head::Crested: {
        m.ball({head.at({0.f, 0.f, 0.06f}), head.f, head.r, head.u}, {0.155f, 0.15f, 0.13f}, k.helmet, g);
        const int neck = m.group();
        for (int i = 0; i < 3; ++i) {
            const float u = static_cast<float>(i);
            m.ball({head.at({-0.04f - 0.012f * u, 0.f, 0.01f - 0.05f * u}), head.f, head.r, head.u},
                   {0.165f + 0.022f * u, 0.18f + 0.028f * u, 0.03f}, k.plate, neck);
        }
        m.ball({head.at({0.13f, 0.f, 0.055f}), head.f, head.r, head.u}, {0.07f, 0.12f, 0.018f}, k.helmet, m.group());
        const int crest = m.group();
        const bool tall = k.head == Head::Crested;
        const float reach = tall ? 0.3f : 0.17f;
        for (const float s : {-1.f, 1.f}) {
            m.cone(head.at({0.14f, 0.015f * s, 0.1f}), head.at({0.15f, 0.12f * s, 0.12f + reach * 0.45f}), 0.022f,
                   0.022f, k.trim, crest);
            m.cone(head.at({0.15f, 0.12f * s, 0.12f + reach * 0.45f}),
                   head.at({0.13f, (tall ? 0.17f : 0.1f) * s, 0.12f + reach}), 0.022f, 0.008f, k.trim, crest);
        }
        // Face guard
        m.box({head.at({0.09f, 0.f, -0.07f}), head.f, head.r, head.u}, {0.04f, 0.075f, 0.045f}, 0.03f, k.helmet,
              m.group());
        break;
    }
    }
}

struct Seat {
    bool mounted = false;
    V stirrupR{};
    V stirrupL{};
};

void man(Model &m, const Look &k, const Pose &pose, Weapon kind, const Frame &base, const Seat &seat) {
    // Tip the man over around his feet, then set him on the base.
    const Frame tipped = turned({pose.shift.x, pose.shift.y, pose.shift.z}, pose.tip, pose.roll, pose.yaw).in(base);
    const V pelvis = tipped.at(pose.pelvis);
    const Frame hips =
        turned({}, pose.lean * 0.4f, pose.side * 0.4f, pose.twist * 0.3f).in({pelvis, tipped.f, tipped.r, tipped.u});
    const Frame body = turned({}, pose.lean, pose.side, pose.twist).in({pelvis, tipped.f, tipped.r, tipped.u});
    const V chest = body.at({0.f, 0.f, 0.4f});
    const Frame trunk{chest, body.f, body.r, body.u};
    const float bulk = k.heavy ? 1.12f : 1.f;

    // Legs
    for (const float s : {1.f, -1.f}) {
        const V hip = hips.at({0.f, 0.1f * s, -0.02f});
        const V foot =
            seat.mounted ? (s > 0.f ? seat.stirrupR : seat.stirrupL) : tipped.at(s > 0.f ? pose.footR : pose.footL);
        const V pole = tipped.dir(seat.mounted ? V{1.f, 0.75f * s, 0.35f} : V{1.f, 0.18f * s, 0.1f});
        const V ankle = foot + tipped.u * 0.05f;
        const V knee = joint(hip, ankle, 0.42f, 0.42f, pole);
        const int leg = m.group();
        m.cone(hip, knee, 0.105f, 0.078f, k.pants, leg);
        m.cone(knee, ankle, 0.075f, 0.055f, k.pants, leg);
        const int shin = m.group();
        m.cone(mix(knee, ankle, 0.35f), ankle, 0.074f, 0.064f, k.boots, shin);
        m.cone(ankle - tipped.u * 0.02f, ankle + tipped.f * 0.15f - tipped.u * 0.035f, 0.055f, 0.042f, k.boots, shin);
        // Thigh guard hanging from the belt
        const V mid = mix(hip, knee, 0.45f);
        const V along = unit(knee - hip);
        const V out = unit(tipped.f * (seat.mounted ? 0.25f : 0.8f) + tipped.r * (seat.mounted ? 0.8f * s : 0.35f * s) +
                           tipped.u * (seat.mounted ? 0.7f : 0.f));
        const V normal = unit(out - along * dot(out, along));
        const V across = cross(along, normal);
        m.box({mid + normal * 0.09f, normal, across, -along}, {0.03f, 0.125f * bulk, 0.2f}, 0.025f,
              k.heavy ? k.plate : k.armour, m.group());
    }
    // Skirt behind and before
    if (!seat.mounted) {
        m.cone(hips.at({-0.01f, 0.f, 0.02f}), hips.at({-0.02f, 0.f, -0.16f}), 0.155f * bulk, 0.185f * bulk, k.coat,
               m.group());
    } else {
        m.cone(hips.at({0.f, 0.f, 0.03f}), hips.at({-0.05f, 0.f, -0.06f}), 0.16f * bulk, 0.2f * bulk, k.coat,
               m.group());
    }

    // Trunk
    const int torso = m.group();
    m.ball({body.at({0.f, 0.f, 0.29f}), body.f, body.r, body.u}, {0.145f * bulk, 0.2f * bulk, 0.27f}, k.armour, torso);
    m.ball({body.at({0.f, 0.f, 0.1f}), body.f, body.r, body.u}, {0.14f * bulk, 0.175f * bulk, 0.13f}, k.armour, torso);
    const int belt = m.group();
    m.ball({body.at({0.f, 0.f, 0.07f}), body.f, body.r, body.u}, {0.155f * bulk, 0.19f * bulk, 0.035f}, k.trim, belt);
    if (k.cape >= 0) {
        const float fly = seat.mounted ? 0.34f : 0.16f;
        const int cape = m.group();
        for (int i = 0; i < 4; ++i) {
            const float u = static_cast<float>(i) / 3.f;
            m.box({body.at({-0.15f - fly * u * u, 0.f, 0.42f - 0.46f * u}), body.f, body.r, body.u},
                  {0.03f, 0.17f + 0.08f * u, 0.12f}, 0.03f, k.cape, cape);
        }
    }
    if (k.sashimono) {
        m.cone(body.at({-0.17f, 0.f, 0.05f}), body.at({-0.2f, 0.f, 1.35f}), 0.014f, 0.012f, k.wood, m.group());
        m.box({body.at({-0.2f, 0.13f, 1.02f}), body.f, body.r, body.u}, {0.012f, 0.125f, 0.31f}, 0.01f, k.banner,
              m.group());
    }

    // Arms and weapon
    const V handR = trunk.at(pose.right);
    const V aim = unit(trunk.dir(pose.aim));
    const V handL = pose.grip > 0.01f ? handR + aim * pose.grip : trunk.at(pose.left);
    for (const float s : {1.f, -1.f}) {
        const V shoulder = trunk.at({0.f, 0.21f * bulk * s, 0.06f});
        V hand = s > 0.f ? handR : handL;
        const V stretch = hand - shoulder;
        if (len(stretch) > 0.58f) {
            hand = shoulder + unit(stretch) * 0.58f;
        }
        const V elbow = joint(shoulder, hand, 0.3f, 0.29f, trunk.dir({-0.35f, 0.75f * s, -0.7f}));
        const int arm = m.group();
        m.cone(shoulder, elbow, 0.082f, 0.066f, k.coat, arm);
        m.cone(elbow, hand, 0.064f, 0.05f, k.coat, arm);
        m.cone(mix(elbow, hand, 0.45f), mix(elbow, hand, 0.92f), 0.066f, 0.056f, k.heavy ? k.plate : k.trim, m.group());
        m.ball({hand}, {0.052f, 0.052f, 0.052f}, k.skin, m.group());
        // Shoulder guard
        const V along = unit(elbow - shoulder);
        const V outward = unit(trunk.dir({0.f, s, 0.35f}) - along * dot(trunk.dir({0.f, s, 0.35f}), along));
        const V guard = shoulder + along * 0.12f + outward * 0.075f;
        m.box({guard, outward, cross(along, outward), -along},
              {0.026f, k.heavy ? 0.12f : 0.085f, k.heavy ? 0.15f : 0.1f}, 0.024f, k.plate, m.group());
    }
    if (kind != Weapon::None) {
        const V edge =
            kind == Weapon::Sabre || kind == Weapon::Katana ? trunk.dir({0.35f, 0.f, -1.f}) : V{0.f, 0.f, -1.f};
        weapon(m, k, kind, handR, aim, edge);
    }

    // Head, a little large so faces and helmets read at a distance
    const Frame head = turned({}, pose.nod, 0.f, pose.look).in({trunk.at({0.02f, 0.f, 0.29f}), body.f, body.r, body.u});
    const int face = m.group();
    m.cone(trunk.at({0.f, 0.f, 0.12f}), head.at({0.f, 0.f, -0.05f}), 0.07f, 0.065f, k.skin, face);
    m.ball({head.at({0.01f, 0.f, 0.f}), head.f, head.r, head.u}, {0.125f, 0.112f, 0.14f}, k.skin, face);
    helmet(m, k, head);
}

struct HorsePose {
    float height = 0.f;
    float pitch = 0.f; // nose down
    float neck = 0.f;  // raised neck
    float nod = 0.f;
    float tail = 0.f;
    std::array<V, 4> feet{{{0.55f, 0.15f, 0.f}, {0.55f, -0.15f, 0.f}, {-0.62f, 0.16f, 0.f}, {-0.62f, -0.16f, 0.f}}};
    V shift{};
    float tip = 0.f;
    float roll = 0.f;
};

// Returns the saddle frame and the stirrups.
struct Mount {
    Frame saddle;
    V stirrupR{};
    V stirrupL{};
};

Mount horse(Model &m, const HorseLook &k, const HorsePose &pose, bool saddled) {
    const Frame root = turned(pose.shift, pose.tip, pose.roll, 0.f);
    const Frame body = turned({0.f, 0.f, 1.08f + pose.height}, pose.pitch, 0.f, 0.f).in(root);
    const int trunk = m.group();
    m.ball({body.at({0.f, 0.f, 0.f}), body.f, body.r, body.u}, {0.62f, 0.25f, 0.29f}, k.coat, trunk);
    m.ball({body.at({0.5f, 0.f, 0.03f}), body.f, body.r, body.u}, {0.3f, 0.235f, 0.31f}, k.coat, trunk);
    m.ball({body.at({-0.52f, 0.f, 0.05f}), body.f, body.r, body.u}, {0.34f, 0.26f, 0.3f}, k.coat, trunk);
    // Neck and head
    const V withers = body.at({0.6f, 0.f, 0.16f});
    const V poll = body.at({1.f + 0.12f * (1.f - pose.neck), 0.f, 0.52f + 0.2f * pose.neck});
    m.cone(withers, poll, 0.23f, 0.135f, k.coat, trunk);
    m.cone(body.at({0.62f, 0.f, -0.04f}), mix(withers, poll, 0.75f), 0.22f, 0.155f, k.coat, trunk);
    const V muzzle = poll + body.dir({0.4f - 0.1f * pose.nod, 0.f, -0.32f - 0.16f * pose.nod});
    const int skull = m.group();
    m.cone(poll, mix(poll, muzzle, 0.55f), 0.15f, 0.115f, k.coat, skull);
    m.cone(mix(poll, muzzle, 0.5f), muzzle, 0.112f, 0.08f, k.coat, skull);
    m.ball({muzzle}, {0.085f, 0.078f, 0.075f}, k.sock, skull);
    for (const float s : {1.f, -1.f}) {
        m.cone(poll + body.dir({-0.02f, 0.06f * s, 0.08f}), poll + body.dir({0.f, 0.085f * s, 0.21f}), 0.036f, 0.01f,
               k.coat, m.group());
    }
    // Bridle
    const int bridle = m.group();
    m.cone(mix(poll, muzzle, 0.62f) + body.dir({0.f, 0.085f, 0.f}),
           mix(poll, muzzle, 0.62f) + body.dir({0.f, -0.085f, 0.f}), 0.045f, 0.045f, k.leather, bridle);
    // Mane
    const int mane = m.group();
    for (int i = 0; i < 5; ++i) {
        const float u = static_cast<float>(i) / 4.f;
        const V at = mix(withers, poll, u) + body.dir({-0.09f, 0.f, 0.13f - 0.02f * u});
        m.ball({at, body.f, body.r, body.u}, {0.09f, 0.035f, 0.11f}, k.mane, mane);
    }
    m.cone(poll + body.dir({0.05f, 0.f, 0.1f}), poll + body.dir({0.14f, 0.f, 0.02f}), 0.04f, 0.025f, k.mane, mane);
    // Tail
    const int tail = m.group();
    const V dock = body.at({-0.84f, 0.f, 0.16f});
    const V mid = dock + root.dir({-0.16f - 0.26f * pose.tail, 0.f, -0.16f + 0.16f * pose.tail});
    const V tip = mid + root.dir({-0.06f - 0.34f * pose.tail, 0.04f * pose.tail, -0.42f + 0.3f * pose.tail});
    m.cone(dock, mid, 0.05f, 0.075f, k.mane, tail);
    m.cone(mid, tip, 0.075f, 0.025f, k.mane, tail);
    // Legs
    for (std::size_t i = 0; i < 4; ++i) {
        const bool fore = i < 2;
        const float s = i % 2 == 0 ? 1.f : -1.f;
        const V hip = body.at({fore ? 0.56f : -0.56f, 0.13f * s, fore ? -0.12f : -0.06f});
        const V foot = root.at(pose.feet[i]) + root.u * 0.08f;
        const V pole = body.dir(fore ? V{1.f, 0.f, 0.1f} : V{-1.f, 0.f, 0.05f});
        const V fetlock = foot + body.dir({fore ? -0.02f : -0.03f, 0.f, 0.1f});
        const V knee = joint(hip, fetlock, fore ? 0.44f : 0.47f, fore ? 0.42f : 0.46f, pole);
        const int leg = m.group();
        m.cone(hip, knee, fore ? 0.115f : 0.15f, 0.062f, k.coat, leg);
        m.cone(knee, fetlock, 0.058f, 0.042f, k.sock, leg);
        m.cone(fetlock, foot, 0.044f, 0.046f, k.sock, leg);
        m.cone(foot, foot - root.u * 0.045f + root.f * 0.015f, 0.052f, 0.066f, k.hoof, m.group());
    }
    if (k.barded) {
        // Breast and neck lames
        const int bard = m.group();
        m.ball({body.at({0.63f, 0.f, -0.02f}), body.f, body.r, body.u}, {0.22f, 0.262f, 0.27f}, k.bard, bard);
        const int crest = m.group();
        m.box({mix(poll, muzzle, 0.4f) + body.dir({0.055f, 0.f, 0.085f}), unit(muzzle - poll), body.r,
               unit(cross(unit(muzzle - poll), body.r)) * -1.f},
              {0.13f, 0.045f, 0.02f}, 0.02f, k.trim, crest);
        // Red tassels under the breast strap
        for (const float s : {-0.6f, 0.f, 0.6f}) {
            const V at = body.at({0.84f - 0.12f * std::abs(s), 0.24f * s, -0.12f});
            m.cone(at, at - root.u * 0.16f, 0.035f, 0.05f, k.cloth, m.group());
        }
    }
    Mount mount;
    if (saddled) {
        const int cloth = m.group();
        m.ball({body.at({-0.1f, 0.f, 0.02f}), body.f, body.r, body.u}, {0.36f, 0.275f, 0.29f}, k.cloth, cloth);
        const int edge = m.group();
        for (const float s : {1.f, -1.f}) {
            m.box({body.at({-0.1f, 0.262f * s, -0.17f}), body.f, body.r, body.u}, {0.33f, 0.022f, 0.05f}, 0.02f, k.trim,
                  edge);
        }
        const int seat = m.group();
        m.ball({body.at({-0.1f, 0.f, 0.27f}), body.f, body.r, body.u}, {0.25f, 0.17f, 0.075f}, k.leather, seat);
        m.cone(body.at({0.12f, -0.08f, 0.34f}), body.at({0.12f, 0.08f, 0.34f}), 0.05f, 0.05f, k.leather, seat);
        m.cone(body.at({-0.32f, -0.1f, 0.34f}), body.at({-0.32f, 0.1f, 0.34f}), 0.05f, 0.05f, k.leather, seat);
    }
    mount.saddle = {body.at({-0.08f, 0.f, 0.36f}), body.f, body.r, body.u};
    mount.stirrupR = body.at({0.12f, 0.36f, -0.3f});
    mount.stirrupL = body.at({0.12f, -0.36f, -0.3f});
    return mount;
}

float wave(float t) { return std::sin(t * 2.f * kPi); }

HorsePose gait(Clip clip, float t) {
    HorsePose p;
    if (clip == Clip::Idle) {
        p.neck = 0.55f + 0.12f * wave(t);
        p.nod = 0.25f + 0.2f * wave(t + 0.2f);
        p.tail = 0.12f + 0.12f * wave(t * 2.f);
        p.feet[2].z = 0.03f * std::max(0.f, wave(t));
        return p;
    }
    const bool run = clip == Clip::Run;
    // Footfalls: right fore, left fore, right hind, left hind. Walk is a four-beat, the gallop a gathered bound.
    const std::array<float, 4> phase =
        run ? std::array<float, 4>{0.42f, 0.55f, 0.f, 0.12f} : std::array<float, 4>{0.25f, 0.75f, 0.f, 0.5f};
    const float stance = run ? 0.3f : 0.6f;
    const float reach = run ? 0.56f : 0.26f;
    const float lift = run ? 0.42f : 0.17f;
    for (std::size_t i = 0; i < 4; ++i) {
        float u = t + 1.f - phase[i];
        u -= std::floor(u);
        float x = 0.f;
        float z = 0.f;
        if (u < stance) {
            x = mix(reach, -reach, u / stance);
        } else {
            const float v = (u - stance) / (1.f - stance);
            x = mix(-reach, reach, smooth(v));
            z = std::sin(v * kPi) * lift;
        }
        p.feet[i].x += x + (run && i < 2 ? 0.1f : 0.f);
        p.feet[i].z += z;
    }
    if (run) {
        p.height = 0.075f * wave(t + 0.02f);
        p.pitch = -0.1f * wave(t + 0.22f);
        p.neck = -0.05f + 0.2f * wave(t + 0.3f);
        p.nod = -0.25f;
        p.tail = 0.85f + 0.12f * wave(t);
    } else {
        p.height = 0.018f * wave(t * 2.f);
        p.neck = 0.45f + 0.1f * wave(t * 2.f);
        p.nod = 0.2f;
        p.tail = 0.2f + 0.08f * wave(t);
    }
    return p;
}

// Legs and hips of a man walking or running.
Pose step(float t, bool run, float lean) {
    Pose p;
    const float reach = run ? 0.42f : 0.24f;
    const float lift = run ? 0.3f : 0.12f;
    const float stance = run ? 0.4f : 0.6f;
    const auto foot = [&](float phase) {
        float u = t + phase;
        u -= std::floor(u);
        if (u < stance) {
            return V{mix(reach, -reach, u / stance), 0.f, 0.f};
        }
        const float v = (u - stance) / (1.f - stance);
        return V{mix(-reach, reach, smooth(v)), 0.f, std::sin(v * kPi) * lift};
    };
    p.footR = p.footR + foot(0.f);
    p.footL = p.footL + foot(0.5f);
    p.pelvis.z = (run ? 0.82f : 0.85f) + (run ? 0.045f : 0.02f) * std::cos(t * 4.f * kPi + 0.6f);
    p.lean = lean;
    p.twist = 0.16f * wave(t + 0.25f) * (run ? 1.4f : 1.f);
    return p;
}

// ---- Clips on foot -------------------------------------------------------------------------------------------

// How a man of each trade carries his weapon when nothing is happening.
void carry(Pose &p, Weapon kind, bool moving) {
    switch (kind) {
    case Weapon::Spear:
        if (moving) {
            p.right = {0.2f, 0.2f, -0.22f};
            p.aim = unit({0.62f, -0.06f, 0.78f});
            p.grip = 0.36f;
        } else {
            p.right = {0.26f, 0.24f, -0.12f};
            p.aim = unit({0.02f, 0.02f, 1.f});
            p.left = {0.06f, -0.27f, -0.42f};
        }
        break;
    case Weapon::Matchlock:
        // At the port, across the chest.
        p.right = {0.2f, 0.18f, -0.3f};
        p.aim = unit({0.3f, -0.62f, 0.72f});
        p.grip = 0.38f;
        break;
    case Weapon::Katana:
        if (moving) {
            p.right = {0.2f, 0.26f, -0.26f};
            p.aim = unit({-0.35f, 0.25f, 0.95f});
            p.grip = 0.f;
            p.left = {0.24f, -0.22f, -0.26f};
        } else {
            p.right = {0.3f, 0.1f, -0.3f};
            p.aim = unit({0.72f, -0.08f, 0.7f});
            p.grip = 0.f;
            p.left = {0.28f, 0.02f, -0.36f};
        }
        break;
    default:
        break;
    }
}

Pose stance(float depth, float width, float drop) {
    Pose p;
    p.pelvis = {0.f, 0.f, 0.86f - drop};
    p.footR = {-depth, width, 0.f};
    p.footL = {depth, -width, 0.f};
    return p;
}

Pose footPose(Weapon kind, Clip clip, float t) {
    switch (clip) {
    case Clip::Idle: {
        Pose p = stance(0.05f, 0.13f, 0.02f);
        carry(p, kind, false);
        p.pelvis.z += 0.008f * wave(t);
        p.lean = 0.05f + 0.015f * wave(t);
        p.look = 0.25f * wave(t);
        p.right.z += 0.01f * wave(t);
        return p;
    }
    case Clip::Walk:
    case Clip::Run: {
        const bool run = clip == Clip::Run;
        Pose p = step(t, run, run ? 0.3f : 0.12f);
        carry(p, kind, true);
        p.right.z += 0.02f * wave(t * 2.f);
        if (kind == Weapon::Katana) {
            p.left.x += 0.16f * wave(t);
        }
        p.nod = run ? -0.18f : 0.f;
        return p;
    }
    case Clip::Flee: {
        Pose p = step(t, true, 0.38f);
        p.right = {0.25f + 0.24f * wave(t), 0.26f, -0.1f + 0.12f * wave(t)};
        p.left = {0.25f - 0.24f * wave(t), -0.26f, -0.1f - 0.12f * wave(t)};
        p.look = 0.75f * smooth(wave(t) * 0.5f + 0.5f);
        p.nod = -0.12f;
        return p;
    }
    case Clip::Hit: {
        Pose a = stance(0.12f, 0.15f, 0.05f);
        carry(a, kind, false);
        Pose b = stance(0.22f, 0.18f, 0.14f);
        carry(b, kind, false);
        b.lean = -0.38f;
        b.twist = 0.45f;
        b.nod = -0.3f;
        b.left = {0.1f, -0.42f, 0.05f};
        b.pelvis.x = -0.12f;
        return keyed({{0.f, a}, {0.35f, b}, {1.f, a}}, t);
    }
    case Clip::Guard: {
        Pose a = stance(0.1f, 0.14f, 0.04f);
        carry(a, kind, false);
        Pose b = stance(0.34f, 0.15f, 0.2f);
        if (kind == Weapon::Spear) {
            b.right = {-0.06f, 0.24f, -0.3f};
            b.aim = unit({1.f, -0.14f, 0.16f});
            b.grip = 0.46f;
            b.lean = 0.22f;
        } else if (kind == Weapon::Matchlock) {
            b.right = {0.2f, 0.12f, 0.08f};
            b.aim = unit({1.f, -0.06f, 0.f});
            b.grip = 0.4f;
            b.lean = 0.08f;
            b.pelvis.z = 0.8f;
        } else {
            b.right = {0.12f, 0.16f, 0.12f};
            b.aim = unit({0.1f, 0.12f, 1.f});
            b.left = {0.12f, 0.06f, 0.03f};
            b.lean = 0.1f;
        }
        return keyed({{0.f, a}, {1.f, b}}, t);
    }
    case Clip::AttackA:
        if (kind == Weapon::Spear) {
            // Level thrust, both hands, a long lunge.
            Pose a = stance(0.28f, 0.14f, 0.14f);
            a.right = {-0.16f, 0.24f, -0.24f};
            a.aim = unit({1.f, -0.12f, 0.1f});
            a.grip = 0.46f;
            a.lean = 0.1f;
            a.twist = 0.4f;
            Pose b = stance(0.46f, 0.12f, 0.26f);
            b.pelvis.x = 0.16f;
            b.footL.x = 0.62f;
            b.right = {0.34f, 0.14f, -0.12f};
            b.aim = unit({1.f, -0.06f, 0.02f});
            b.grip = 0.3f;
            b.lean = 0.42f;
            b.twist = -0.2f;
            return keyed({{0.f, a}, {0.28f, a}, {0.5f, b}, {0.64f, b}, {1.f, a}}, t);
        } else {
            // A cut from over the right shoulder, or a clubbed gun.
            Pose a = stance(0.16f, 0.15f, 0.06f);
            a.right = {0.24f, 0.12f, -0.2f};
            a.aim = unit({0.7f, -0.05f, 0.7f});
            a.left = {0.2f, 0.02f, -0.28f};
            Pose b = stance(0.2f, 0.15f, 0.05f);
            b.right = {-0.05f, 0.22f, 0.36f};
            b.left = {0.02f, 0.06f, 0.3f};
            b.aim = unit({-0.55f, 0.35f, 0.75f});
            b.lean = -0.12f;
            b.twist = 0.55f;
            Pose c = stance(0.4f, 0.14f, 0.2f);
            c.pelvis.x = 0.14f;
            c.footL.x = 0.52f;
            c.right = {0.46f, 0.f, -0.06f};
            c.left = {0.36f, -0.06f, -0.14f};
            c.aim = unit({0.95f, -0.2f, 0.f});
            c.lean = 0.34f;
            c.twist = -0.3f;
            Pose d = c;
            d.right = {0.26f, -0.22f, -0.38f};
            d.left = {0.18f, -0.2f, -0.42f};
            d.aim = unit({0.35f, -0.7f, -0.6f});
            d.twist = -0.6f;
            return keyed({{0.f, a}, {0.32f, b}, {0.5f, c}, {0.66f, d}, {1.f, a}}, t);
        }
    case Clip::AttackB:
        if (kind == Weapon::Spear) {
            // The long spear is beaten down on the enemy's heads.
            Pose a = stance(0.22f, 0.14f, 0.08f);
            a.right = {0.12f, 0.2f, -0.2f};
            a.aim = unit({0.7f, -0.05f, 0.7f});
            a.grip = 0.42f;
            Pose b = stance(0.2f, 0.14f, 0.f);
            b.right = {0.02f, 0.18f, 0.12f};
            b.aim = unit({0.12f, -0.02f, 1.f});
            b.grip = 0.4f;
            b.lean = -0.16f;
            Pose c = stance(0.42f, 0.14f, 0.24f);
            c.right = {0.24f, 0.12f, -0.2f};
            c.aim = unit({1.f, -0.04f, -0.12f});
            c.grip = 0.38f;
            c.lean = 0.42f;
            return keyed({{0.f, a}, {0.32f, b}, {0.5f, c}, {0.66f, c}, {1.f, a}}, t);
        } else {
            // A rising backhand from the left hip.
            Pose a = stance(0.16f, 0.15f, 0.06f);
            a.right = {0.24f, 0.12f, -0.2f};
            a.aim = unit({0.7f, -0.05f, 0.7f});
            a.left = {0.2f, 0.02f, -0.28f};
            Pose b = stance(0.24f, 0.16f, 0.18f);
            b.right = {0.14f, -0.24f, -0.28f};
            b.left = {0.08f, -0.24f, -0.34f};
            b.aim = unit({-0.3f, -0.9f, -0.1f});
            b.twist = -0.6f;
            b.lean = 0.2f;
            Pose c = stance(0.36f, 0.15f, 0.12f);
            c.right = {0.44f, 0.2f, 0.08f};
            c.left = {0.34f, 0.1f, 0.f};
            c.aim = unit({0.9f, 0.35f, 0.3f});
            c.twist = 0.2f;
            c.lean = 0.2f;
            Pose d = c;
            d.right = {0.16f, 0.4f, 0.26f};
            d.left = {0.06f, -0.3f, -0.1f};
            d.aim = unit({-0.1f, 0.75f, 0.65f});
            d.twist = 0.6f;
            return keyed({{0.f, a}, {0.32f, b}, {0.5f, c}, {0.66f, d}, {1.f, a}}, t);
        }
    case Clip::Shoot:
    case Clip::ShootKneel: {
        const bool kneel = clip == Clip::ShootKneel;
        Pose a = stance(0.24f, 0.13f, 0.07f);
        if (kneel) {
            a.pelvis = {-0.05f, 0.f, 0.46f};
            a.footR = {-0.42f, 0.13f, 0.03f};
            a.footL = {0.28f, -0.14f, 0.f};
        }
        a.right = {0.2f, 0.1f, 0.1f};
        a.aim = unit({1.f, -0.05f, 0.f});
        a.grip = 0.4f;
        a.lean = 0.1f;
        a.nod = 0.08f;
        Pose b = a;
        b.right = {0.08f, 0.13f, 0.17f};
        b.aim = unit({1.f, -0.02f, 0.24f});
        b.lean = -0.13f;
        b.twist = 0.18f;
        return keyed({{0.f, a}, {0.36f, a}, {0.5f, b}, {1.f, a}}, t);
    }
    case Clip::Load: {
        // Butt grounded: powder down the barrel, three strokes of the ramrod, then prime the pan.
        Pose a = stance(0.06f, 0.16f, 0.06f);
        a.left = {0.32f, -0.08f, -0.18f};
        a.right = {0.3f, 0.02f, -0.62f};
        a.aim = unit({0.08f, -0.04f, 1.f});
        a.grip = 0.44f;
        a.lean = 0.2f;
        a.nod = 0.35f;
        a.right.z += 0.05f * wave(t * 3.f);
        a.lean += 0.05f * wave(t * 3.f);
        return a;
    }
    case Clip::FallBack: {
        Pose a = stance(0.1f, 0.15f, 0.05f);
        carry(a, kind, false);
        Pose b = stance(0.2f, 0.18f, 0.12f);
        b.lean = -0.45f;
        b.nod = -0.5f;
        b.right = {-0.05f, 0.5f, 0.2f};
        b.left = {-0.05f, -0.5f, 0.24f};
        b.aim = unit({-0.3f, 0.8f, 0.5f});
        b.tip = -0.35f;
        Pose c = b;
        c.tip = -1.42f;
        c.pelvis.z = 0.84f;
        c.lean = 0.f;
        c.footR = {0.08f, 0.2f, 0.12f};
        c.footL = {-0.02f, -0.22f, 0.02f};
        c.shift = {-0.2f, 0.f, 0.1f};
        c.right = {0.f, 0.52f, 0.1f};
        c.left = {-0.05f, -0.5f, -0.02f};
        c.aim = unit({0.f, 0.9f, 0.45f});
        c.look = 0.7f;
        Pose d = c;
        d.tip = -1.52f;
        d.footR.x = 0.02f;
        d.shift = {-0.24f, 0.f, 0.08f};
        return keyed({{0.f, a}, {0.22f, b}, {0.62f, c}, {0.72f, d}, {1.f, d}}, t);
    }
    case Clip::FallFront: {
        Pose a = stance(0.1f, 0.15f, 0.05f);
        carry(a, kind, false);
        // Knees give way first.
        Pose b = stance(0.f, 0.16f, 0.4f);
        b.footR = {-0.36f, 0.15f, 0.03f};
        b.footL = {-0.3f, -0.17f, 0.03f};
        b.lean = 0.35f;
        b.nod = 0.4f;
        b.right = {0.2f, 0.28f, -0.4f};
        b.left = {0.2f, -0.05f, -0.24f};
        b.aim = unit({0.6f, 0.7f, 0.2f});
        Pose c = stance(0.f, 0.16f, 0.f);
        c.pelvis = {0.f, 0.f, 0.84f};
        c.tip = 1.5f;
        c.shift = {-0.35f, 0.f, 0.14f};
        c.lean = 0.f;
        c.right = {0.12f, 0.38f, 0.3f};
        c.left = {0.12f, -0.36f, -0.2f};
        c.aim = unit({0.f, 0.5f, 0.85f});
        c.look = -0.6f;
        c.footR = {-0.05f, 0.2f, 0.02f};
        c.footL = {0.02f, -0.18f, 0.16f};
        return keyed({{0.f, a}, {0.36f, b}, {0.74f, c}, {1.f, c}}, t);
    }
    default:
        return stance(0.05f, 0.13f, 0.02f);
    }
}

// ---- Clips in the saddle ---------------------------------------------------------------------------------------

Pose seated() {
    Pose p;
    p.pelvis = {0.f, 0.f, 0.02f};
    p.lean = 0.04f;
    // The left hand keeps the reins.
    p.left = {0.32f, -0.08f, -0.24f};
    p.right = {0.16f, 0.3f, -0.26f};
    p.aim = unit({0.25f, 0.16f, 0.95f});
    return p;
}

Pose riderPose(Weapon kind, Clip clip, float t) {
    Pose p = seated();
    switch (clip) {
    case Clip::Idle:
        p.look = 0.3f * wave(t);
        p.lean += 0.015f * wave(t);
        return p;
    case Clip::Walk:
        p.lean = 0.06f + 0.02f * wave(t * 2.f);
        return p;
    case Clip::Run:
        // Up in the stirrups, weapon ready.
        p.pelvis.z = 0.09f + 0.03f * wave(t + 0.4f);
        p.lean = 0.42f + 0.05f * wave(t);
        p.nod = -0.3f;
        p.right = {0.12f, 0.36f, 0.08f + 0.03f * wave(t)};
        p.aim = kind == Weapon::Sabre ? unit({-0.1f, 0.3f, 0.95f}) : unit({0.75f, 0.2f, 0.62f});
        p.left = {0.4f, -0.06f, -0.2f};
        return p;
    case Clip::AttackA:
    case Clip::Sweep: {
        Pose a = clip == Clip::Sweep ? riderPose(kind, Clip::Run, 0.f) : p;
        a.lean = 0.1f;
        Pose b = p;
        b.pelvis.z = 0.1f;
        b.right = {-0.08f, 0.3f, 0.42f};
        b.aim = unit({-0.6f, 0.25f, 0.75f});
        b.twist = 0.5f;
        b.lean = -0.05f;
        Pose c = p;
        c.pelvis.z = 0.06f;
        c.right = {0.36f, 0.42f, -0.06f};
        c.aim = unit({0.8f, 0.35f, -0.5f});
        c.side = 0.35f;
        c.lean = 0.4f;
        c.twist = -0.1f;
        Pose d = c;
        d.right = {-0.05f, 0.5f, -0.34f};
        d.aim = unit({-0.35f, 0.3f, -0.9f});
        d.side = 0.42f;
        return keyed({{0.f, a}, {0.34f, b}, {0.5f, c}, {0.66f, d}, {1.f, a}}, t);
    }
    case Clip::AttackB: {
        Pose a = p;
        a.lean = 0.1f;
        Pose b = p;
        b.right = {0.16f, -0.24f, 0.2f};
        b.aim = unit({-0.2f, -0.75f, 0.6f});
        b.twist = -0.55f;
        b.side = -0.1f;
        Pose c = p;
        c.right = {0.44f, 0.2f, -0.02f};
        c.aim = unit({0.92f, 0.1f, -0.3f});
        c.lean = 0.4f;
        c.side = 0.2f;
        Pose d = p;
        d.right = {0.06f, 0.52f, 0.02f};
        d.aim = unit({0.f, 0.95f, 0.2f});
        d.twist = 0.5f;
        d.side = 0.2f;
        return keyed({{0.f, a}, {0.34f, b}, {0.5f, c}, {0.66f, d}, {1.f, a}}, t);
    }
    case Clip::Shoot: {
        Pose a = p;
        a.right = {0.3f, 0.2f, 0.04f};
        a.aim = unit({1.f, 0.f, 0.08f});
        a.lean = 0.12f;
        Pose b = a;
        b.right = {0.16f, 0.24f, 0.14f};
        b.aim = unit({0.9f, 0.f, 0.5f});
        b.lean = -0.1f;
        return keyed({{0.f, p}, {0.24f, a}, {0.38f, a}, {0.5f, b}, {0.8f, a}, {1.f, p}}, t);
    }
    case Clip::Hit: {
        Pose b = p;
        b.lean = -0.4f;
        b.side = -0.25f;
        b.twist = 0.4f;
        b.nod = -0.3f;
        b.right = {-0.05f, 0.5f, 0.1f};
        return keyed({{0.f, p}, {0.35f, b}, {1.f, p}}, t);
    }
    case Clip::Rear: {
        Pose b = p;
        b.lean = 0.5f;
        b.right = {0.05f, 0.4f, 0.3f};
        b.aim = unit({0.1f, 0.3f, 0.95f});
        b.left = {0.42f, -0.06f, -0.04f};
        return keyed({{0.f, p}, {0.35f, b}, {0.7f, b}, {1.f, p}}, t);
    }
    case Clip::FallBack: {
        // Out of the saddle over the shoulder as the horse goes down.
        Pose b = p;
        b.lean = 0.5f;
        b.right = {0.3f, 0.45f, 0.3f};
        b.left = {0.4f, -0.4f, 0.25f};
        b.aim = unit({0.5f, 0.6f, 0.6f});
        return keyed({{0.f, p}, {0.3f, b}, {1.f, b}}, t);
    }
    default:
        return p;
    }
}

HorsePose horsePose(Clip clip, float t) {
    switch (clip) {
    case Clip::Idle:
    case Clip::Walk:
    case Clip::Run:
        return gait(clip, t);
    case Clip::Sweep:
    case Clip::Shoot: {
        // Two bounds of the gallop.
        const float u = t * 2.f;
        return gait(Clip::Run, u - std::floor(u));
    }
    case Clip::AttackA:
    case Clip::AttackB: {
        HorsePose p = gait(Clip::Idle, t * 0.5f);
        p.neck = 0.8f;
        p.nod = 0.5f;
        p.pitch = 0.05f * wave(t);
        p.feet[0].z = 0.12f * std::max(0.f, wave(t));
        p.feet[1].x += 0.08f * wave(t);
        return p;
    }
    case Clip::Hit: {
        HorsePose p = gait(Clip::Idle, 0.f);
        p.neck = 1.f;
        p.nod = -0.4f + 0.6f * t;
        p.pitch = -0.1f * std::sin(t * kPi);
        return p;
    }
    case Clip::Rear: {
        HorsePose p = gait(Clip::Idle, 0.f);
        const float up = smooth(t / 0.38f) * (1.f - smooth((t - 0.62f) / 0.38f));
        p.pitch = -0.78f * up;
        p.height = 0.42f * up;
        p.neck = 0.6f + 0.5f * up;
        p.nod = 0.7f * up;
        p.tail = 0.2f + 0.3f * up;
        p.feet[0] = mix(p.feet[0], V{0.92f, 0.16f, 1.12f + 0.12f * wave(t * 3.f)}, up);
        p.feet[1] = mix(p.feet[1], V{0.98f, -0.16f, 0.98f - 0.12f * wave(t * 3.f)}, up);
        p.feet[2].x += 0.24f * up;
        p.feet[3].x += 0.14f * up;
        return p;
    }
    case Clip::FallBack: {
        HorsePose p = gait(Clip::Run, 0.55f);
        const float knees = smooth(t / 0.35f);
        const float over = smooth((t - 0.22f) / 0.42f);
        p.pitch = 0.42f * knees * (1.f - over) + 0.02f;
        p.height = -0.34f * knees * (1.f - over);
        p.neck = 0.1f - 0.5f * knees;
        p.nod = 0.6f;
        p.tail = 0.7f - 0.5f * over;
        p.feet[0] = mix(p.feet[0], V{0.32f, 0.16f, 0.12f}, knees);
        p.feet[1] = mix(p.feet[1], V{0.42f, -0.16f, 0.16f}, knees);
        p.feet[2] = mix(p.feet[2], V{-0.72f, 0.18f, 0.1f}, over);
        p.feet[3] = mix(p.feet[3], V{-0.86f, -0.14f, 0.2f}, over);
        p.roll = 1.45f * over;
        p.shift = {0.f, -0.62f * over, 0.24f * over};
        return p;
    }
    default:
        return gait(Clip::Idle, t);
    }
}

} // namespace

Model build(Figure figure, Clip clip, float t) {
    Model m;
    if (figure == Figure::Horse) {
        const HorseLook look = horseOf(m, figure);
        horse(m, look, horsePose(clip, t), true);
        return m;
    }
    const Look look = lookOf(m, figure);
    if (tq::mountedFigure(figure)) {
        const HorseLook coat = horseOf(m, figure);
        const Mount mount = horse(m, coat, horsePose(clip, t), true);
        // The retainers and the wings club and fire the three-eyed gun; swords are for the commanders and the melee.
        const bool gun = clip == Clip::Shoot;
        const Weapon kind = gun ? Weapon::HandGun : figure == Figure::JpGeneral ? Weapon::Katana : Weapon::Sabre;
        Seat seat{true, mount.stirrupR, mount.stirrupL};
        Pose pose = riderPose(kind, clip, t);
        Frame base = mount.saddle;
        if (clip == Clip::FallBack) {
            // From the saddle to the ground ahead of the horse, on the back.
            const float fly = smooth((t - 0.12f) / 0.5f);
            const Frame level{mount.saddle.o};
            const V land{0.95f, 0.72f, 0.16f};
            const V at = mix(level.o, land, fly) + V{0.f, 0.f, 0.3f * std::sin(std::clamp(fly, 0.f, 1.f) * kPi)};
            base = turned(at, 0.2f + 1.45f * fly, 0.5f * fly, 0.5f * fly);
            const float loose = smooth(t / 0.3f);
            seat.stirrupR = mix(mount.stirrupR, base.at({0.2f, 0.24f, -0.68f}), loose);
            seat.stirrupL = mix(mount.stirrupL, base.at({-0.06f, -0.26f, -0.76f}), loose);
        }
        man(m, look, pose, kind, base, seat);
        return m;
    }
    if (figure == Figure::MingThrown) {
        Pose pose = footPose(Weapon::None, clip, 0.25f + 0.75f * t);
        // Comes down from saddle height.
        const float drop = 1.f - smooth(t / 0.55f);
        pose.shift.z += 1.05f * drop;
        pose.shift.x += (clip == Clip::FallFront ? -0.3f : 0.3f) * drop;
        man(m, look, pose, Weapon::None, {}, {});
        return m;
    }
    const Weapon kind = figure == Figure::JpSpear ? Weapon::Spear
                        : figure == Figure::JpGun ? Weapon::Matchlock
                                                  : Weapon::Katana;
    man(m, look, footPose(kind, clip, t), clip == Clip::Flee ? Weapon::None : kind, {}, {});
    return m;
}

} // namespace figures
