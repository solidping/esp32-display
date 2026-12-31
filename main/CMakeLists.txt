if(CONFIG_DISPLAY_QEMU)
    set(board_src board_qemu.c wifi_qemu.c)
elseif(CONFIG_DISPLAY_SMALL)
    set(board_src board_c6lcd147.c wifi.c)
else()
    set(board_src board.c chime.c sound.c touch.c wifi.c)
endif()

# Without touch: set up from a phone, and nobody to choose the reason of a report.
if(CONFIG_DISPLAY_SMALL)
    list(APPEND board_src dns.c portal.c)
    set(pages portal.html)
else()
    list(APPEND board_src form.c report.c)
endif()

if(CONFIG_DISPLAY_REMOTE)
    list(APPEND board_src remote.c)
endif()

idf_component_register(
    SRCS main.c api.c console.c health.c link.c log.c name.c parse.c screen.c settings.c setup.c state.c status.c
         update.c url.c
         ${board_src}
    INCLUDE_DIRS .
    EMBED_TXTFILES ${pages}
    PRIV_REQUIRES app_update cjson esp_app_format esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_ledc esp_driver_rmt
                  esp_driver_spi esp_eth esp_event esp_http_client esp_http_server esp_lcd esp_netif esp_psram esp_timer
                  esp_wifi esp-tls lvgl lwip mbedtls monocypher nvs_flash tcp_transport ui)
