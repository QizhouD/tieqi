#pragma once

#include <span>

namespace tq {

class Mind;

// A behaviour tree. Every unit walks its tree from the root at each think, so a branch higher up always interrupts one
// below it and nothing has to be remembered between thinks except what the unit itself carries (stance, post, act).
// That is why there is no "running" result: an action that takes time simply succeeds again at the next think.
struct Node {
    enum class Kind : unsigned char {
        Select,   // the first child that succeeds
        Sequence, // every child in turn, until one fails
        Leaf,     // a question or an action
    };
    using Leaf = bool (*)(Mind &);

    const char *name = "";
    Kind kind = Kind::Leaf;
    std::span<const Node> children;
    Leaf leaf = nullptr;
};

constexpr Node act(const char *name, Node::Leaf leaf) { return {name, Node::Kind::Leaf, {}, leaf}; }
constexpr Node select(const char *name, std::span<const Node> children) {
    return {name, Node::Kind::Select, children, nullptr};
}
constexpr Node sequence(const char *name, std::span<const Node> children) {
    return {name, Node::Kind::Sequence, children, nullptr};
}

// Runs a node. The name of the last leaf that succeeded is kept in the mind.
bool run(const Node &node, Mind &mind);

} // namespace tq
