#include "windows_input.hpp"

#include <cstdio>

using namespace basalt;
using namespace basalt::preview;

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%d: %s\n", __LINE__, #x);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (false)

int main() {
    CHECK(!lock_key('R', false) && lock_key('R', true) == LockKey::history_search);
    CHECK(!lock_key(VK_DELETE, false) && lock_key(VK_DELETE, true) == LockKey::erase_word_right);
    CHECK(lock_key(VK_BACK, true) == LockKey::erase_word_left &&
          lock_key(VK_BACK, false) == LockKey::backspace);
    CHECK(lock_key(VK_LEFT, true) == LockKey::word_left &&
          lock_key(VK_RIGHT, false) == LockKey::right);
    CHECK(lock_key(VK_F2, false) == LockKey::commands && !lock_key(VK_F9, false));
    CHECK(session_key(VK_F8, 0) == LockKey::sessions && !session_key(VK_F8, 1));
    CHECK(!session_key(VK_F8, 2) && !session_key(VK_F9, 0));
    CHECK(!editor_key('Z', false, true) && editor_key('Z', true, true) == LockKey::editor_redo);
    CHECK(editor_key('Z', true, false) == LockKey::editor_undo &&
          editor_key('S', true, false) == LockKey::commands);
    CHECK(editor_key(VK_DELETE, true, false) == LockKey::editor_delete);
    CHECK(!editor_key(VK_UP, false, false) && editor_key(VK_UP, false, true) == LockKey::select_up);
    CHECK(editor_key(VK_DOWN, true, true) == LockKey::select_down);
    CHECK(!editor_key(VK_RETURN, true, false) && lock_key(VK_RETURN, false) == LockKey::enter);
    return 0;
}
