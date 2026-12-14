### allows you to just put stb in the "target link library"
add_library(stb INTERFACE)
target_include_directories(stb INTERFACE stb/)
