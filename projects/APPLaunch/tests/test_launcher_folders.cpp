#include "model/launcher_folder_model.hpp"
#include <cassert>
#include <set>
#include <string>

int main() {
    using namespace launcher_folders;
    assert(classify("Settings") == Folder::Root);
    assert(classify("Store") == Folder::Root);
    assert(classify("Voice Chat") == Folder::AI);
    assert(classify("Claude") == Folder::AI);
    assert(classify("Retro-Zero") == Folder::Games);
    assert(classify("Snake") == Folder::Games);
    assert(classify("Rec") == Folder::Media);
    assert(classify("LoRa Scanner") == Folder::Radio);
    assert(classify("IR Remote") == Folder::Radio);
    assert(classify("ESP32-C5 Spectrum") == Folder::Radio);
    assert(classify("My Apps") == Folder::Development);
    assert(classify("CLI") == Folder::Development);
    assert(classify("Mountable") == Folder::System);
    assert(classify("Files") == Folder::Tools);
    assert(classify("A future installed app") == Folder::Tools);
    assert(classify("cOdEx") == Folder::AI);
    std::set<Folder> ids;
    std::set<std::string> labels;
    for (const auto &folder : definitions) {
        assert(folder.id != Folder::Root);
        assert(ids.insert(folder.id).second);
        assert(labels.insert(folder.title).second);
        assert(std::string(title(folder.id)) == folder.title);
    }
    assert(ids.size() == 7);
}
