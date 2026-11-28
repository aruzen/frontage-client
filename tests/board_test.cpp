#include "obj/board.hpp"
#include <iostream>
#include <stdexcept>
namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
}
int main() {
    using frontage::Board;
    try {
        Board board;
        std::array<bool, Board::CELLS> occupied{};
        for (const auto& unit : board.units()) {
            check(unit.cell < Board::CELLS && !occupied[unit.cell], "Initial units overlap or are outside the board");
            occupied[unit.cell] = true;
        }
        check(!board.click(0) && !board.selected(), "Empty click selected a unit");
        const auto origin = board.units()[0].cell;
        check(board.click(origin) && board.selected() == 0u, "Unit was not selected");
        check(!board.click(Board::CELLS) && board.selected() == 0u, "Invalid click changed selection");
        check(board.click(board.units()[4].cell) && board.selected() == 4u, "Occupied click should change selection without capturing");
        check(board.moves() == 0, "Selection changed the move count");
        board.deselect();
        check(!board.selected(), "Cancel did not clear selection");
        board.click(origin); board.click(origin);
        check(!board.selected(), "Repeated click did not cancel selection");
        board.click(origin);
        check(board.click(0) && board.units()[0].cell == 0 && !board.unit_at(origin), "Move did not update both cells");
        check(board.moves() == 1 && !board.selected(), "Move did not finish selection");
        board.reset();
        check(board.moves() == 0 && !board.selected() && board.units()[0].cell == origin, "Reset did not restore the board");
        std::cout << "Board checks passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
