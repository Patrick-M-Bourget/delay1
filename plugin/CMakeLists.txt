# Keep host identity stable across releases.
plugkit_add_effect(delay1
    PRODUCT_NAME "delay1"
    COMPANY_NAME "Patrick Bourget"
    BUNDLE_ID "com.pbourget.delay1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Dl01
    UI_MODULE delay
    LTO "${DELAY1_LTO}"
    STRIP "${DELAY1_STRIP}")
