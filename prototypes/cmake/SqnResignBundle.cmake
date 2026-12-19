# The linker's ad-hoc signature is made before JUCE has finished the bundle (Info.plist,
# resources, moduleinfo.json), so the bundle seal is wrong. Re-sign ad hoc once it is final.
function(sqn_resign_bundle target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND codesign --force --sign - --timestamp=none
            "$<TARGET_BUNDLE_DIR:${target}>"
        VERBATIM)
endfunction()
