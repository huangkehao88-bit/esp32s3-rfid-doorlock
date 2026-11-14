set(src_dirs
            RFID
            OLED
            SERVO
            BEEP
            LED
            ENCODER
            KEY
            LIGHT)

set(include_dirs
            RFID
            OLED
            SERVO
            BEEP
            LED
            ENCODER
            KEY
            LIGHT)

set(requires
            driver
            esp_adc
            nvs_flash)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})

component_compile_options(-ffast-math -O3 -Wno-error=format=-Wno-format)
