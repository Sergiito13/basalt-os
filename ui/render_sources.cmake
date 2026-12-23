# Shared renderer source manifest (desktop and ESP-IDF use identical modules).
set(BASALT_RENDER_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/src/pixel_ui.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/render_primitives.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/render_chrome.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/render_terminal.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/render_welcome.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/render_documents.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/render_system.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/render_apps.cpp")
