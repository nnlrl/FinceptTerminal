if(NOT DEFINED YTDLP_SOURCE OR NOT DEFINED YTDLP_DEST)
    message(FATAL_ERROR "bundle_ytdlp.cmake requires YTDLP_SOURCE and YTDLP_DEST")
endif()

if(NOT EXISTS "${YTDLP_SOURCE}")
    if(YTDLP_REQUIRED)
        message(FATAL_ERROR
            "yt-dlp source is missing: ${YTDLP_SOURCE}. "
            "Re-run CMake configuration with network access or set FINCEPT_YTDLP_EXE.")
    endif()

    if(EXISTS "${YTDLP_DEST}")
        message(WARNING
            "yt-dlp source is missing: ${YTDLP_SOURCE}. "
            "Keeping the existing bundled executable at ${YTDLP_DEST}.")
    else()
        message(WARNING
            "yt-dlp source is missing: ${YTDLP_SOURCE}. "
            "Skipping the optional bundle. Video playback will be unavailable.")
    endif()
    return()
endif()

file(COPY_FILE "${YTDLP_SOURCE}" "${YTDLP_DEST}" ONLY_IF_DIFFERENT)
if(UNIX)
    file(CHMOD "${YTDLP_DEST}"
        PERMISSIONS
            OWNER_READ OWNER_WRITE OWNER_EXECUTE
            GROUP_READ GROUP_EXECUTE
            WORLD_READ WORLD_EXECUTE)
endif()
