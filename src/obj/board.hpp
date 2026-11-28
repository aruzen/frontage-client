#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace frontage {
struct Unit { unsigned artwork; unsigned side; unsigned cell; };
// Placement sandbox; combat and turn rules are independent of rendering.
class Board {
public:
    static constexpr unsigned SIZE = 7;
    static constexpr unsigned CELLS = SIZE * SIZE;
    Board();
    void reset();
    bool click(unsigned cell);
    void deselect();
    const std::array<Unit, 8>& units() const { return _units; }
    std::optional<unsigned> selected() const { return _selected; }
    std::optional<unsigned> unit_at(unsigned cell) const;
    unsigned moves() const { return _moves; }
private:
    std::array<Unit, 8> _units{};
    std::optional<unsigned> _selected;
    unsigned _moves = 0;
};
}
