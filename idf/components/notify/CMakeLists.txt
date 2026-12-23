idf_component_register(
    SRCS "src/notify.c" "src/email.c" "src/push.c" "src/push_template.c"
    INCLUDE_DIRS "include"
    REQUIRES core net esp_http_client esp-tls mbedtls lwip
)
