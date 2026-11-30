include($ENV{HELLFORGE}/app/sdk/cmake/HellForgeMod.cmake)

# Every .cpp under src, the kit included, as HellForge takes them
file(GLOB_RECURSE sources CONFIGURE_DEPENDS "src/*.cpp")
hellforge_add_mod(stratagem_slots ${sources})
