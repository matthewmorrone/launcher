#pragma once

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct app;

// Selection state for the home layout that shows every folder as a column:
// left/right picks the column, up/down picks the app inside it.
namespace launcher_columns {

struct Entry {
    std::string name;
    std::string icon;
    const app *item = nullptr;
    bool fresh = false; // newly installed and not opened yet
};

struct Column {
    std::string title;
    std::vector<Entry> apps;
    std::size_t row = 0;
    bool loose = false; // the apps that are in no folder

    bool has_fresh() const
    {
        return std::any_of(apps.begin(), apps.end(), [](const Entry &entry) { return entry.fresh; });
    }
};

enum class Move {
    None,
    Slide, // the target was already on screen next to the selection
    Jump,  // wrapped around the end of the list
};

class Model {
public:
    // Replaces the columns. Each column keeps its selected app by name, and
    // the selected column is kept by title; both fall back to the old index.
    // An app being carried is let go.
    void set_columns(std::vector<Column> next)
    {
        before_carry_.clear();
        next.erase(std::remove_if(next.begin(), next.end(),
                                  [](const Column &column) { return column.apps.empty(); }),
                   next.end());
        std::size_t selected = next.empty() ? 0 : std::min(selected_, next.size() - 1);
        for (std::size_t i = 0; i < next.size(); ++i) {
            Column &column = next[i];
            column.row = 0;
            for (const Column &old : columns_) {
                if (old.title != column.title || old.apps.empty()) continue;
                column.row = std::min(old.row, column.apps.size() - 1);
                for (std::size_t row = 0; row < column.apps.size(); ++row)
                    if (column.apps[row].name == old.apps[old.row].name) {
                        column.row = row;
                        break;
                    }
                break;
            }
            if (selected_ < columns_.size() && columns_[selected_].title == column.title)
                selected = i;
        }
        columns_ = std::move(next);
        selected_ = selected;
    }

    void rename(const std::string &old, const std::string &title)
    {
        for (Column &column : columns_)
            if (column.title == old) column.title = title;
    }

    void clear_fresh(const std::string &name)
    {
        for (Column &column : columns_)
            for (Entry &entry : column.apps)
                if (entry.name == name) entry.fresh = false;
    }

    const std::vector<Column> &columns() const { return columns_; }
    std::size_t selected() const { return selected_; }

    // The column `offset` places from the selected one. The row of columns is
    // a loop once it is long enough that nothing would appear on both sides.
    const Column *column(int offset) const
    {
        const int count = static_cast<int>(columns_.size());
        int index = static_cast<int>(selected_) + offset;
        if (count >= 3) index = ((index % count) + count) % count;
        return index < 0 || index >= count ? nullptr : &columns_[static_cast<std::size_t>(index)];
    }

    // The app `offset` places from the selected one of `column`; rows end.
    static const Entry *entry(const Column *column, int offset)
    {
        if (!column) return nullptr;
        const int row = static_cast<int>(column->row) + offset;
        return row < 0 || row >= static_cast<int>(column->apps.size())
            ? nullptr : &column->apps[static_cast<std::size_t>(row)];
    }

    const Entry *current() const { return entry(column(0), 0); }

    Move move_column(int direction)
    {
        const std::size_t count = columns_.size();
        if (count < 2) return Move::None;
        const Move move = step(selected_, count, direction);
        return count >= 3 ? Move::Slide : move;
    }

    Move move_row(int direction)
    {
        if (columns_.empty() || columns_[selected_].apps.size() < 2) return Move::None;
        return step(columns_[selected_].row, columns_[selected_].apps.size(), direction);
    }

    // Carrying: the selected app is picked up, moves along with the selection,
    // and stays where it is put down. Columns it leaves empty remain until then.
    bool holding() const { return !before_carry_.empty(); }

    bool pick_up()
    {
        if (holding() || !current()) return false;
        before_carry_ = columns_;
        selected_before_carry_ = selected_;
        left_at_.clear();
        return true;
    }

    Move carry_row(int direction)
    {
        if (!holding()) return Move::None;
        Column &column = columns_[selected_];
        if (direction < 0 ? column.row == 0 : column.row + 1 >= column.apps.size()) return Move::None;
        const std::size_t target = direction < 0 ? column.row - 1 : column.row + 1;
        std::swap(column.apps[column.row], column.apps[target]);
        column.row = target;
        return Move::Slide;
    }

    Move carry_column(int direction)
    {
        if (!holding()) return Move::None;
        Column &from = columns_[selected_];
        const std::size_t left = selected_;
        // Only slide or stop: with two columns the loop would hide which is which.
        if (columns_.size() < 3 && (direction < 0 ? left == 0 : left + 1 == columns_.size()))
            return Move::None;
        const Move move = move_column(direction);
        if (move == Move::None) return move;
        Entry carried = std::move(from.apps[from.row]);
        from.apps.erase(from.apps.begin() + static_cast<std::ptrdiff_t>(from.row));
        left_at_[left] = from.row;
        if (from.row && from.row >= from.apps.size()) --from.row;
        // Above the app selected there, or where it was when it passed before.
        Column &to = columns_[selected_];
        const auto passed = left_at_.find(selected_);
        if (passed != left_at_.end()) to.row = passed->second;
        to.row = std::min(to.row, to.apps.size());
        to.apps.insert(to.apps.begin() + static_cast<std::ptrdiff_t>(to.row), std::move(carried));
        return move;
    }

    bool carried_elsewhere() const
    {
        return holding() && (selected_ != selected_before_carry_ ||
                             before_carry_[selected_].row != columns_[selected_].row);
    }

    void put_down() { before_carry_.clear(); }

    bool cancel_carry()
    {
        if (!holding()) return false;
        columns_ = std::move(before_carry_);
        before_carry_.clear();
        selected_ = selected_before_carry_;
        return true;
    }

    bool select_column(std::size_t index)
    {
        if (index >= columns_.size() || index == selected_) return false;
        selected_ = index;
        return true;
    }

    bool select_column(const std::string &title)
    {
        for (std::size_t i = 0; i < columns_.size(); ++i)
            if (columns_[i].title == title) return select_column(i);
        return false;
    }

private:
    static Move step(std::size_t &index, std::size_t count, int direction)
    {
        const bool wraps = direction < 0 ? index == 0 : index + 1 == count;
        if (direction < 0) index = wraps ? count - 1 : index - 1;
        else index = wraps ? 0 : index + 1;
        return wraps ? Move::Jump : Move::Slide;
    }

    std::vector<Column> columns_;
    std::size_t selected_ = 0;
    std::vector<Column> before_carry_; // empty unless an app is being carried
    std::size_t selected_before_carry_ = 0;
    std::map<std::size_t, std::size_t> left_at_; // column -> row the carried app had there
};

} // namespace launcher_columns
