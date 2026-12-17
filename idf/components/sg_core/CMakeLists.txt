# sg_core - the portable core (plan 21 §6.2, D2). The files of core/ are compiled where they are,
# unchanged, each named here (no glob: a file added under core/ enters this build only by an edit
# here, and row D.11 shows it first). core/ includes nothing but the C++ standard library (I4,
# test_core_purity); this component therefore names no IDF component it requires (row D.9).
# core/sig_edit is not part of either image.
idf_build_get_property(SG_REPO SG_REPO)

idf_component_register(
    SRCS
        "${SG_REPO}/core/app_core/AppState.cpp"
        "${SG_REPO}/core/app_core/Dispatch.cpp"
        "${SG_REPO}/core/app_core/Executor.cpp"
        "${SG_REPO}/core/app_core/Json.cpp"
        "${SG_REPO}/core/app_core/Net.cpp"
        "${SG_REPO}/core/app_core/NetExec.cpp"
        "${SG_REPO}/core/app_core/NetFsm.cpp"
        "${SG_REPO}/core/app_core/Saved.cpp"
        "${SG_REPO}/core/app_core/Stored.cpp"
        "${SG_REPO}/core/app_core/Text.cpp"
        "${SG_REPO}/core/app_core/UiPolicy.cpp"
        "${SG_REPO}/core/sig_model/Profile.cpp"
        "${SG_REPO}/core/sig_codec/Crc32.cpp"
        "${SG_REPO}/core/sig_codec/ProfileJson.cpp"
        "${SG_REPO}/core/sig_codec/Record.cpp"
        "${SG_REPO}/core/sig_compile/Compile.cpp"
        "${SG_REPO}/core/sig_compile/Events.cpp"
        "${SG_REPO}/core/rec_store/PackStore.cpp"
        "${SG_REPO}/core/link_proto/Base64.cpp"
        "${SG_REPO}/core/link_proto/Line.cpp"
        "${SG_REPO}/core/link_proto/Session.cpp"
        "${SG_REPO}/core/link_ws/Sha1.cpp"
        "${SG_REPO}/core/link_ws/Ws.cpp"
        "${SG_REPO}/core/app_profile/AppProfile.cpp"
    INCLUDE_DIRS
        "${SG_REPO}/core"
        "${SG_REPO}/ports")

# Every warning is an error here (row D.9); never relaxed on this component (plan 21 §12a item 1).
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror)
