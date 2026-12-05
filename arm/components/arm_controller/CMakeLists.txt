idf_component_register(SRCS "arm_controller.c"
                    INCLUDE_DIRS "include"
                    PRIV_REQUIRES drv8711 arm_communication esp_driver_gpio)
