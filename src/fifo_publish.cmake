# Only the local MFC used by the lifted jobs is changed. Keep all lock-line
# and reservation paths, completion hooks and notifications unchanged.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${spudir}/spu_dma.h")
file(READ "${spudir}/spu_dma.h" src)
tp_edit("extern uint8_t* vm_base;" "extern uint8_t* vm_base;\nextern __declspec(thread) uint32_t tp_dispatch_bin;\nextern void tp_copy_unreserved(uint8_t*,const uint8_t*,uint32_t,uint32_t);")
tp_edit("            } else {\n                memcpy(ea_ptr, ls_ptr, size);\n                for (uint32_t a = a0;" "            } else {\n                if(tp_dispatch_bin==0x664d80)tp_copy_unreserved(ea_ptr,ls_ptr,size,(uint32_t)ea);\n                else memcpy(ea_ptr,ls_ptr,size);\n                for (uint32_t a = a0;")
string(PREPEND src "#include \"${CMAKE_CURRENT_LIST_DIR}/water_sample.h\"\n")
tp_edit("    uint8_t* ea_ptr = vm_base + (uint32_t)ea;" [=[    uint8_t* ea_ptr = vm_base + (uint32_t)ea;
    if (tp_water_current && tp_water_transfer(tp_water_current,mfc_is_put(cmd),ls_ptr,ea_ptr,(uint32_t)ea,size))return 0;]=])
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/tp_dma.h" "${src}")
