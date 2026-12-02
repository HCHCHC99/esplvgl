set(UI_DIR ./ui)
file(GLOB_RECURSE UI_SRCS ${UI_DIR}/*.c)

idf_component_register(SRCS "main.c"
                            "lcd_tk015/lcd_tk015.c"
                            "myui/myui.c"
                            "hyn/hyn_chips/hyn_cst8xxT.c"
                            "hyn/hyn_core.c"
                            "hyn/hyn_i2c.c"
                            "hyn/hyn_ts_ext.c"
                            ${UI_SRCS}
                    INCLUDE_DIRS ""
                                ${UI_DIR}
                                "lcd_tk015"
                                "myui"
                                "hyn"
                                "hyn/hyn_chips"
                                )
