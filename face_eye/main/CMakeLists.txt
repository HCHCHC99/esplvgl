idf_component_register(SRCS "main.cpp"
                    INCLUDE_DIRS "."
                    REQUIRES BSP espressif__esp32-camera spiffs nvs_flash driver esp_lcd)
