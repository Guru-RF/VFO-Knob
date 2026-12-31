# The radio interface: the implementation is the chosen radio's client
# (tci_client or icom_client), picked in the top-level CMakeLists.txt. Only
# the defaults for what a client need not have live here.
idf_build_get_property(native_pan VFO_NATIVE_PAN)
if(native_pan)
    set(pan_source "radio_pan.c")
    set(pan_deps net_prov vfo_core)
endif()
idf_component_register(SRCS "radio_found.c" ${pan_source} INCLUDE_DIRS "include"
                       PRIV_REQUIRES ${pan_deps})
