add_library(basalt_core STATIC src/system_identity.cpp src/card.cpp src/shell.cpp src/shell_search.cpp src/shell_tools.cpp src/file_browser.cpp src/text_editor.cpp src/file_viewer.cpp src/resource_monitor.cpp src/appearance.cpp src/apps.cpp src/wifi_inspector.cpp)
target_include_directories(basalt_core PUBLIC include)
target_compile_features(basalt_core PUBLIC cxx_std_17)
target_compile_definitions(basalt_core PRIVATE BASALT_VERSION="${PROJECT_VERSION}")
