#include "editor_app.hpp"

int main(int /*argc*/, char** /*argv*/) {
    just::EditorApp app;
    if (!app.init()) {
        return 1;
    }
    app.run();
    app.shutdown();
    return 0;
}
