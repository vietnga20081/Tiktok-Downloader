function(ttd_check_standalone_pe binary_path label_name)
    if(NOT EXISTS "${binary_path}")
        message(FATAL_ERROR "[Phase 5] File nhúng ${label_name} không tồn tại: ${binary_path}")
    endif()

    find_program(TTD_OBJDUMP_PROG NAMES objdump)
    if(TTD_OBJDUMP_PROG)
        execute_process(
            COMMAND "${TTD_OBJDUMP_PROG}" -p "${binary_path}"
            OUTPUT_VARIABLE pe_info
            ERROR_QUIET
        )
        string(TOLOWER "${pe_info}" pe_lower)
        if(pe_lower MATCHES "dll name:[ \t]*python3")
            message(WARNING
                "[Phase 5] CẢNH BÁO: '${binary_path}' phụ thuộc vào Python DLL (pip script wrapper), "
                "KHÔNG phải bản yt-dlp.exe độc lập (PyInstaller/standalone).")
        endif()
    endif()
endfunction()

function(ttd_generate_embedded_resources out_qrc_var)
    set(gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated_resources")
    file(MAKE_DIRECTORY "${gen_dir}")

    set(notices_src "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt")
    set(notices_dst "${gen_dir}/THIRD_PARTY_NOTICES.txt")
    configure_file("${notices_src}" "${notices_dst}" COPYONLY)

    set(icon_qrc_block "")
    set(icon_src "${CMAKE_CURRENT_SOURCE_DIR}/resources/app_icon.png")
    if(EXISTS "${icon_src}")
        configure_file("${icon_src}" "${gen_dir}/app_icon.png" COPYONLY)
        string(CONCAT icon_qrc_block
            "    <qresource prefix=\"/icons\">\n"
            "        <file alias=\"app_icon.png\">app_icon.png</file>\n"
            "    </qresource>\n")
    endif()

    set(manifest_entries "")
    set(qrc_helper_entries "")

    if(TTD_EMBED_YTDLP_PATH)
        ttd_check_standalone_pe("${TTD_EMBED_YTDLP_PATH}" "yt-dlp.exe")
        set(yt_dst "${gen_dir}/yt-dlp.exe")
        configure_file("${TTD_EMBED_YTDLP_PATH}" "${yt_dst}" COPYONLY)
        file(SHA256 "${yt_dst}" yt_sha256)
        file(SIZE "${yt_dst}" yt_size)
        string(APPEND manifest_entries
            "    {\n"
            "      \"fileName\": \"yt-dlp.exe\",\n"
            "      \"resourcePath\": \":/runtime/yt-dlp.exe\",\n"
            "      \"sha256\": \"${yt_sha256}\",\n"
            "      \"size\": ${yt_size}\n"
            "    }")
        string(APPEND qrc_helper_entries "        <file alias=\"yt-dlp.exe\">yt-dlp.exe</file>\n")
    endif()

    if(TTD_EMBED_FFMPEG_PATH)
        ttd_check_standalone_pe("${TTD_EMBED_FFMPEG_PATH}" "ffmpeg.exe")
        set(ff_dst "${gen_dir}/ffmpeg.exe")
        configure_file("${TTD_EMBED_FFMPEG_PATH}" "${ff_dst}" COPYONLY)
        file(SHA256 "${ff_dst}" ff_sha256)
        file(SIZE "${ff_dst}" ff_size)
        if(NOT manifest_entries STREQUAL "")
            string(APPEND manifest_entries ",\n")
        endif()
        string(APPEND manifest_entries
            "    {\n"
            "      \"fileName\": \"ffmpeg.exe\",\n"
            "      \"resourcePath\": \":/runtime/ffmpeg.exe\",\n"
            "      \"sha256\": \"${ff_sha256}\",\n"
            "      \"size\": ${ff_size}\n"
            "    }")
        string(APPEND qrc_helper_entries "        <file alias=\"ffmpeg.exe\">ffmpeg.exe</file>\n")
    endif()

    set(manifest_file "${gen_dir}/runtime_manifest.json")
    file(WRITE "${manifest_file}"
        "{\n"
        "  \"appVersion\": \"${PROJECT_VERSION}\",\n"
        "  \"helpers\": [\n"
        "${manifest_entries}\n"
        "  ]\n"
        "}\n"
    )

    set(qrc_file "${gen_dir}/app_embedded.qrc")
    file(WRITE "${qrc_file}"
        "<RCC>\n"
        "${icon_qrc_block}"
        "    <qresource prefix=\"/docs\">\n"
        "        <file alias=\"THIRD_PARTY_NOTICES.txt\">THIRD_PARTY_NOTICES.txt</file>\n"
        "    </qresource>\n"
        "    <qresource prefix=\"/runtime\">\n"
        "        <file alias=\"runtime_manifest.json\">runtime_manifest.json</file>\n"
        "${qrc_helper_entries}"
        "    </qresource>\n"
        "</RCC>\n"
    )

    set(${out_qrc_var} "${qrc_file}" PARENT_SCOPE)
endfunction()
