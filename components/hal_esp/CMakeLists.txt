# Device implementation of components/ui/include/hal.h.
# Uses ui's header by path (not REQUIRES ui) so ui can depend on this
# component without a cycle; ui PRIV_REQUIRES it, which also puts it after
# ui on the link line.
idf_component_register(SRCS "hal_esp.c"
                       PRIV_INCLUDE_DIRS "../ui/include"
                       PRIV_REQUIRES ws_bsp nvs_flash rid net sound)
