# Fence the very first write in the label callback, before it can touch
# the previous tick's in-place records. Pair only the actual submission.
set(original "${RECOMP_DIR}/ppu_recomp_010.cpp")
set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_water_ppu.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
file(READ "${original}" src)
string(PREPEND src "extern \"C\" void tp_water_wait(unsigned);\nextern \"C\" void tp_water_submit(unsigned);\n")
string(PREPEND src "extern \"C\" void tp_water_generated(unsigned);\n")
tp_edit("        @@LOCAL(010,23799,64,0710697b3e28b3d9)@@" [=[        @@LOCAL(010,23799,64,0710697b3e28b3d9)@@
        tp_water_generated((unsigned)ctx->gpr[17]);]=])
tp_edit("@@LOCAL(010,24475,38,960bdf32df1c817e)@@\n    PPU_MM_SNAP" [=[@@LOCAL(010,24475,38,960bdf32df1c817e)@@
    PPU_MM_SNAP
    tp_water_wait(vm_read32(vm_read32(ctx->gpr[2] + -0x1F34)));]=])
tp_edit("        @@LOCAL(010,23642,41,ba6e20acf2ff7359)@@" [=[        tp_water_submit((unsigned)ctx->gpr[16]);
        @@LOCAL(010,23642,41,ba6e20acf2ff7359)@@]=])
file(WRITE "${local}" "${src}")
get_target_property(units ${PORT_TARGET} SOURCES)
if(NOT "${original}" IN_LIST units)
    message(FATAL_ERROR "Review generated PPU unit for liquid jobs")
endif()
list(REMOVE_ITEM units "${original}")
set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units};${local}")
set_source_files_properties("${local}" PROPERTIES INCLUDE_DIRECTORIES "${RECOMP_DIR}" COMPILE_OPTIONS "-w")
if(TP_AVX2 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_property(SOURCE "${local}" APPEND PROPERTY COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/ppu_fast.h")
endif()

# Observe the isolated stage replay only. The actual injected code also
# checks the explicit toilet switch, stage, practice and replay conditions.
set(actor "${CMAKE_CURRENT_BINARY_DIR}/tp_practice/ppu_recomp_000.cpp")
file(READ "${actor}" src)
tp_edit([=[        @@LOCAL(000,33012,64,54ffcb4a8cfb9e7f)@@]=] "        @@LOCAL(000,33012,64,54ffcb4a8cfb9e7f)@@\n        { const int tp_event=0;\n#include \"${CMAKE_CURRENT_LIST_DIR}/water_actor.inc\"\n        }")
tp_edit([=[        @@LOCAL(000,33199,106,2ed84b0bcde30331)@@]=] "        @@LOCAL(000,33199,106,2ed84b0bcde30331)@@\n        { const int tp_event=1;\n#include \"${CMAKE_CURRENT_LIST_DIR}/water_actor.inc\"\n        }")
tp_edit([=[        @@LOCAL(000,33276,64,703117dc621f1c45)@@]=] "        @@LOCAL(000,33276,64,703117dc621f1c45)@@\n        { const int tp_event=2;\n#include \"${CMAKE_CURRENT_LIST_DIR}/water_actor.inc\"\n        }")
tp_edit([=[        @@LOCAL(000,33290,64,657348b0ebb6b6f6)@@]=] "        @@LOCAL(000,33290,64,657348b0ebb6b6f6)@@\n        { const int tp_event=3;\n#include \"${CMAKE_CURRENT_LIST_DIR}/water_actor.inc\"\n        }")
file(WRITE "${actor}" "${src}")
