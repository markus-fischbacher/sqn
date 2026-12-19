# FROZEN product identifiers. Never change a value after the first beta: hosts would no longer
# find old projects and automation would point at nothing. This is the only place they live.
set(SQN_PRODUCT_NAME      "Sine Qua Non")
set(SQN_COMPANY_NAME      "Klirrwerk")
set(SQN_BUNDLE_ID         "com.klirrwerk.sqn")
set(SQN_AU_MANUFACTURER   "Klrw")   # AU manufacturer code
set(SQN_AU_PLUGIN_CODE    "Sqn1")   # AU subtype
# VST3 component class ID (FUID), 32 hex digits, generated once with uuidgen on 2026-12-19.
# JUCE would otherwise derive it from the two 4-char codes above; we pin it explicitly via
# JUCE_VST3_COMPONENT_CLASS (see src/plugin/CMakeLists.txt). The processor/controller class IDs
# are still derived by JUCE from Klrw + Sqn1, so those two codes are frozen as well.
set(SQN_VST3_COMPONENT_CLASS "88E586DB48B54D1D94430BCE040AB9E8")
