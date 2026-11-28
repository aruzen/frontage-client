#include "board.hpp"
namespace frontage {
Board::Board() { reset(); }
void Board::reset() {
    for (unsigned i = 0; i < 4; ++i) {
        _units[i] = {i, 0, SIZE * 5 + i + 1};
        _units[i + 4] = {3 - i, 1, SIZE + i + 1};
    }
    _selected.reset();
    _moves = 0;
}
std::optional<unsigned> Board::unit_at(unsigned cell) const {
    for (unsigned i = 0; i < _units.size(); ++i)
        if (_units[i].cell == cell) return i;
    return std::nullopt;
}
bool Board::click(unsigned cell) {
    if (cell >= CELLS) return false;
    if (const auto unit = unit_at(cell)) {
        if (_selected == unit) _selected.reset();
        else _selected = unit;
        return true;
    }
    if (!_selected) return false;
    _units[*_selected].cell = cell;
    _selected.reset();
    ++_moves;
    return true;
}
void Board::deselect() { _selected.reset(); }
}
