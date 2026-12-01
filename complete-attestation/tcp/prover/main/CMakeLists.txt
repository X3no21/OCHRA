set(srcs "main.c"
                       "../src/attestation.c"
                       "../src/eth_openeth.c"
                       "../src/memory.c"
                       "../src/puf.c"
                       "../src/resource.c"
                       "../src/task.c"
                       "../src/tcp.c"
                       "../src/utility.c"
                       "../src/wifi.c")

# the background workload of the concurrent-overhead experiment is compiled only into that build
# variant (sdkconfig.defaults.overhead), so the firmware measured everywhere else stays unchanged
if(CONFIG_EXAMPLE_ENABLE_OVERHEAD_WORKLOAD)
    list(APPEND srcs "../src/workload.c")
endif()

# the Verifier's TLS certificate is loaded into the firmware at provisioning; it is generated
# locally (together with the Verifier's private key, which never leaves the host) if missing
set(certs_dir "${CMAKE_CURRENT_LIST_DIR}/../../certs")
if(NOT EXISTS "${certs_dir}/verifier_cert.pem")
    execute_process(COMMAND bash "${certs_dir}/generate_verifier_cert.sh" RESULT_VARIABLE cert_result)
    if(NOT cert_result EQUAL 0)
        message(FATAL_ERROR "Generating the Verifier certificate failed, run certs/generate_verifier_cert.sh")
    endif()
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "../inc"
                       EMBED_TXTFILES "${certs_dir}/verifier_cert.pem"
                       PRIV_REQUIRES esp_partition esp_hw_support mbedtls esp-tls freertos lwip esp_wifi esp_eth esp_netif nvs_flash esp_timer esp_http_client)
