idf_component_register(
    SRCS "main.c"
         "bsp/bsp_display.c"
         "bsp/bsp_touch.c"
         "service/service.c"
         "port/lvgl_port_disp.c"
         "port/lvgl_port_indev.c"
         "app/app.c"
    INCLUDE_DIRS "."
                 "contract"
                 "bsp"
                 "service"
                 "port"
                 "app")
