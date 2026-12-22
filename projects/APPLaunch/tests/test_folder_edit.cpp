#include "model/folder_edit_model.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
int main() {
    launcher_layout::Layout l;
    l.home = {{false,"Settings"},{true,"Games"},{true,"Tools"}};
    l.folders = {{"Games",{"Snake","Retro-Zero"}},{"Tools",{"Files"}}};
    l.icons = {{"Games","A:/share/images/game_100.png"}};
    l.hidden.insert("Camera");
    assert(!folder_edit::rename(l,"Games","Tools").empty());
    assert(!folder_edit::rename(l,"Games"," \t ").empty());
    assert(folder_edit::rename(l,"Games","Arcade").empty());
    assert(l.home[1].name == "Arcade");
    assert(l.folder("Arcade") && l.folder("Arcade")->size() == 2);
    assert(l.icon("Arcade") == "A:/share/images/game_100.png");
    assert(folder_edit::move(l,"Arcade",1));
    assert(l.home[2].name == "Arcade");
    assert(!folder_edit::move(l,"Arcade",1));
    launcher_layout::Layout mixed;
    mixed.home = {{false,"Settings"},{true,"Games"},{false,"Store"},{true,"Tools"}};
    assert(!folder_edit::move(mixed,"Games",-1,true));
    assert(folder_edit::move(mixed,"Games",1,true));
    assert(mixed.home[1].name == "Tools" && mixed.home[2].name == "Store" && mixed.home[3].name == "Games");
    {
        launcher_layout::Layout a;
        a.home = {{false,"Settings"},{true,"Games"},{true,"Empty"},{false,"Gone"},{false,"Share"}};
        a.folders = {{"Games",{"Snake","Uninstalled","Tank"}},{"Empty",{}},{"Tools",{"Files","Hidden"}}};
        a.hidden.insert("Hidden");
        // Snake went from Games to Home, between the two loose apps.
        folder_edit::arrange(a, {{false,"Settings"},{true,"Games"},{true,"Tools"},{false,"Share"}},
                             {{"Games",{"Tank"}},{"Tools",{"Files"}}}, {"Settings","Snake","Share"});
        auto home = [&a] { std::string all; for (const auto &i : a.home) all += (i.folder ? "/" : "") + i.name + " "; return all; };
        assert(home() == "Settings Snake /Games /Tools Share /Empty Gone ");
        assert((*a.folder("Games") == std::vector<std::string>{"Tank","Uninstalled"}));
        assert((*a.folder("Tools") == std::vector<std::string>{"Files","Hidden"}));
        // Reordering loose apps leaves the folders between them in place.
        folder_edit::arrange(a, {{false,"Settings"},{false,"Snake"},{true,"Games"},{true,"Tools"},{false,"Share"}},
                             {{"Games",{"Tank"}},{"Tools",{"Files"}}}, {"Share","Settings","Snake"});
        assert(home() == "Share Settings /Games /Tools Snake /Empty Gone ");
        // The last app of a folder moves out, first into Home; the folder stays known.
        folder_edit::arrange(a, {{true,"Games"},{true,"Tools"},{false,"Share"}},
                             {{"Games",{}},{"Tools",{"Tank","Files","Snake"}}}, {"Settings","Share"});
        assert(home() == "Settings /Games /Tools Share /Empty Gone ");
        assert((*a.folder("Games") == std::vector<std::string>{"Uninstalled"}));
        assert(a.folder("Tools")->front() == "Tank" && a.hidden.count("Hidden"));
    }
    char path[] = "/tmp/zero-folder-test-XXXXXX";
    const char *dir = mkdtemp(path); assert(dir);
    setenv("HOME",dir,1);
    assert(folder_edit::save(l).empty());
    const auto loaded = launcher_layout::load();
    assert(loaded.home[2].name == "Arcade");
    assert(loaded.folder("Arcade")->at(1) == "Retro-Zero");
    assert(loaded.icon("Arcade") == "A:/share/images/game_100.png");
    assert(loaded.hidden.count("Camera") == 1);
    std::filesystem::remove_all(dir);
    std::cout << "Folder rename, duplicate rejection, reorder, icon/member preservation and atomic persistence passed\n";
}
