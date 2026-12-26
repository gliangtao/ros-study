sudo apt install mesa-utils vulkan-tools
glxinfo -B
vulkaninfo --summary
glxinfo -B | grep -E "OpenGL vendor|OpenGL renderer"
