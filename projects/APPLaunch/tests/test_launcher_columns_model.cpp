#include "model/launcher_columns_model.hpp"

#include <cassert>
#include <iostream>

using launcher_columns::Column;
using launcher_columns::Model;
using launcher_columns::Move;

static Column make(const char *title, std::initializer_list<const char *> names)
{
    Column column;
    column.title = title;
    for (const char *name : names) column.apps.push_back({name, "", nullptr});
    return column;
}

int main()
{
    Model model;
    assert(!model.current());
    assert(model.move_column(1) == Move::None && model.move_row(1) == Move::None);

    model.set_columns({make("Home", {"Settings", "Store"}), make("Empty", {}),
                       make("Games", {"Snake", "Tank", "Retro"}), make("Tools", {"Files"})});
    assert(model.columns().size() == 3); // columns without apps are left out
    assert(model.current()->name == "Settings");

    // Left/right loops through the folders and always slides.
    assert(model.column(-1)->title == "Tools" && model.column(1)->title == "Games");
    assert(model.move_column(-1) == Move::Slide && model.current()->name == "Files");
    assert(model.move_row(1) == Move::None);
    assert(model.move_column(1) == Move::Slide && model.current()->name == "Settings");

    // Up/down moves inside one folder, and each folder remembers its app.
    model.move_column(1);
    assert(!Model::entry(model.column(0), -1));
    assert(model.move_row(1) == Move::Slide && model.current()->name == "Tank");
    model.move_column(1);
    model.move_column(-1);
    assert(model.current()->name == "Tank");
    model.move_row(1);
    assert(model.move_row(1) == Move::Jump && model.current()->name == "Snake");
    assert(model.move_row(-1) == Move::Jump && model.current()->name == "Retro");

    // A reload keeps the folder and app even when their positions change.
    model.set_columns({make("Tools", {"Files"}), make("Home", {"Settings"}),
                       make("Games", {"Retro", "Snake"})});
    assert(model.column(0)->title == "Games" && model.current()->name == "Retro");
    model.rename("Games", "Arcade");
    model.set_columns({make("Arcade", {"New", "Retro"}), make("Home", {"Settings"})});
    assert(model.column(0)->title == "Arcade" && model.current()->name == "Retro");

    // An uninstalled app or a removed folder falls back to what is there.
    model.set_columns({make("Home", {"Settings"}), make("Arcade", {"New"})});
    assert(model.current()->name == "New");
    model.set_columns({make("Home", {"Settings"})});
    assert(model.current()->name == "Settings" && model.move_column(1) == Move::None);

    // With two folders neither shows on both sides, so the ends jump.
    model.set_columns({make("Home", {"Settings"}), make("Games", {"Snake"})});
    assert(!model.column(-1) && model.column(1)->title == "Games");
    assert(model.move_column(-1) == Move::Jump && model.current()->name == "Snake");
    assert(model.select_column("Home") && !model.select_column("Home"));
    assert(!model.select_column("Nowhere"));

    // A newly installed app marks its column until it is opened.
    Column games = make("Games", {"Snake", "Tank"});
    games.apps[1].fresh = true;
    model.set_columns({make("Home", {"Settings"}), games});
    assert(!model.columns()[0].has_fresh() && model.columns()[1].has_fresh());
    model.clear_fresh("Snake");
    assert(model.columns()[1].has_fresh());
    model.clear_fresh("Tank");
    assert(!model.columns()[1].has_fresh());
    // Carrying an app: it moves within its column and into others.
    auto names = [&model](std::size_t column) {
        std::string all;
        for (const auto &entry : model.columns()[column].apps) all += entry.name + " ";
        return all;
    };
    model.set_columns({make("Home", {"Settings", "Store"}), make("Games", {"Snake", "Tank", "Retro"}),
                       make("Solo", {"Only"})});
    model.select_column("Games");
    assert(!model.holding() && model.carry_row(1) == Move::None && model.carry_column(1) == Move::None);
    assert(model.pick_up() && !model.pick_up() && !model.carried_elsewhere());
    assert(model.carry_row(-1) == Move::None);
    assert(model.carry_row(1) == Move::Slide && model.carry_row(1) == Move::Slide);
    assert(model.carry_row(1) == Move::None); // no wrapping while carrying
    assert(names(1) == "Tank Retro Snake " && model.current()->name == "Snake" && model.carried_elsewhere());
    // Passing through a column leaves it as it was; coming back finds the old place.
    assert(model.carry_column(-1) == Move::Slide && names(0) == "Snake Settings Store ");
    assert(names(1) == "Tank Retro " && model.columns()[1].apps[model.columns()[1].row].name == "Retro");
    assert(model.carry_column(1) == Move::Slide);
    assert(names(0) == "Settings Store " && names(1) == "Tank Retro Snake ");
    assert(model.cancel_carry() && !model.holding() && !model.cancel_carry());
    assert(names(1) == "Snake Tank Retro " && model.current()->name == "Snake");

    // Taking the only app leaves an empty column until the next rebuild.
    model.select_column("Solo");
    assert(model.pick_up() && model.carry_column(-1) == Move::Slide);
    assert(names(1) == "Only Snake Tank Retro " && names(2).empty());
    assert(!Model::entry(model.column(1), 0) && model.column(1)->title == "Solo");
    assert(model.carry_column(1) == Move::Slide && names(2) == "Only " && !model.carried_elsewhere());
    assert(model.carry_column(1) == Move::Slide && names(0) == "Only Settings Store "); // loops round
    model.put_down();
    assert(!model.holding() && model.current()->name == "Only");
    model.set_columns({make("Home", {"Only", "Settings", "Store"}), make("Games", {"Snake"})});
    assert(model.current()->name == "Only");
    // Two columns do not loop, and a rebuild ends the move.
    assert(model.pick_up() && model.carry_column(-1) == Move::None);
    model.set_columns({make("Home", {"Settings"}), make("Games", {"Only", "Snake"})});
    assert(!model.holding());
    std::cout << "Folder columns: carrying, navigation, remembered rows, reload and small lists passed\n";
}
