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
