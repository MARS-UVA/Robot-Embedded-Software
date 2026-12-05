idf_component_register(SRCS "drv8711.c"
                    INCLUDE_DIRS "include"
                     REQUIRES "esp_driver_gpio" "esp_driver_spi" "esp_driver_ledc")
