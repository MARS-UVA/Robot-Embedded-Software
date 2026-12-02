idf_component_register(SRCS "microROS.c" "microROS_transport.c"
                    INCLUDE_DIRS "include"
                    PRIV_REQUIRES micro_ros_espidf_component esp_driver_usb_serial_jtag)
