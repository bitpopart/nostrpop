idf_component_register(
    SRCS
        "main.c"
        "ui.c"
        "lvgl_port.c"
        "net.c"
        "nostr.c"
        "usbdrive.c"
        "printer.c"
        "board/waveshare_rgb_lcd_port.c"
    INCLUDE_DIRS
        "."
        "board"
    EMBED_FILES
        "art/art0.rgb565"
        "art/art1.rgb565"
        "art/art2.rgb565"
        "beamer/slide1.jpg"
        "beamer/slide2.jpg"
        "beamer/slide3.jpg"
        "beamer/slide4.jpg"
        "beamer/print1.jpg"
        "beamer/print2.jpg"
        "beamer/print3.jpg")

idf_build_get_property(build_components BUILD_COMPONENTS)
if("lvgl" IN_LIST build_components)
    idf_component_get_property(lvgl_lib lvgl COMPONENT_LIB)
elseif("lvgl__lvgl" IN_LIST build_components)
    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
endif()

if(lvgl_lib)
    target_compile_options(${lvgl_lib} PRIVATE -Wno-format)
endif()
