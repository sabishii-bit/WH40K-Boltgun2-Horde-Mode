# Only the reader, runtime and the matching loader go into the local patcher.
# Build the level tables on the destination machine.
set(files "${READER}" "${HELPER}" "${CMAKE_CURRENT_LIST_DIR}/../runtime/main.lua")
if(EXISTS "${LOADER}/dwmapi.dll")
  file(SHA256 "${LOADER}/dwmapi.dll" proxy)
  file(SHA256 "${LOADER}/ue4ss/UE4SS.dll" loader)
  if(NOT proxy STREQUAL "e051c3eac03f01d9da907e62edf0cab5e6c64109b9cd570248d15c85f4cec06c"
      OR NOT loader STREQUAL "1683f2f24e06af25b309aef22ae9d01b49c2fa0fd1604f2f83587adee4ed18fc")
    message(FATAL_ERROR "The loader does not match the tested UE4SS binaries.")
  endif()
  list(APPEND files "${LOADER}/dwmapi.dll" "${LOADER}/ue4ss/UE4SS.dll"
       "${LOADER}/ue4ss/UE4SS-settings.ini" "${LOADER}/ue4ss/LICENSE"
       "${LOADER}/ue4ss/Mods/shared/UEHelpers/UEHelpers.lua")
endif()
set(id 301)
file(WRITE "${OUT}" "#pragma code_page(65001)\n")
foreach(file IN LISTS files)
  file(APPEND "${OUT}" "${id} RCDATA \"${file}\"\n")
  math(EXPR id "${id}+1")
endforeach()
