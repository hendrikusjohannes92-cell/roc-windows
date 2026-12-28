# ═══════════════════════════════════════════════════════════════════════════
#  roc_upstream.cmake  –  which upstream sources get built.
#
#  ROC_ROS_TAG=pinned (default) downloads the exact commits listed here,
#  the ones this tree was built and tested against, as source archives.
#  Any other value is a branch or tag that every ROS 2 repository is cloned
#  at, for example  -DROC_ROS_TAG=jazzy  to follow the branch.
#
#  FETCHCONTENT_SOURCE_DIR_<NAME> (upper case) points a repository at a
#  local checkout instead, as with any FetchContent project.
# ═══════════════════════════════════════════════════════════════════════════

set(ROC_ROS_TAG "pinned" CACHE STRING
  "'pinned', or a branch or tag of the upstream ROS 2 repositories")

# Tips of the jazzy branches on 2026-12-27.
set(ROC_PIN_rcutils_src                    29324273bf3365a33778592019f9ca615baa88ad)
set(ROC_PIN_rmw_src                        8cb94a87cf3f4049abe2d563af893517bf336930)  # 7.3.4
set(ROC_PIN_rosidl_src                     74d03fe78bcd275d05813bd11477b5e152ab61c7)  # 4.6.11
set(ROC_PIN_rcl_src                        a8c02c9b5143cfcab540c66507a7ca885748137a)
set(ROC_PIN_rclc_src                       45ef3de567588652c7f05017a91ea29921dd6862)  # 6.1.2
set(ROC_PIN_rcpputils_src                  67590324311ce4c60fef774205d55c93fe3cf1b6)  # 2.11.4
set(ROC_PIN_ament_index_src                2ccdcb8fd19a364fc793273b5793459207a440b9)  # 1.8.4
set(ROC_PIN_rclcpp_src                     7c1ae1907a37719620ea0424fb581e65e6b06adb)
set(ROC_PIN_rosidl_typesupport_src         9fcbb58b797b35a69dcc8ba111049a08eaa4aba1)  # 3.2.3
set(ROC_PIN_rosidl_dynamic_typesupport_src cb8c54d12c678daa70410bb0626ed8626f561e45)  # 0.1.2
set(ROC_PIN_rcl_logging_src                727920c2592be6deb6983f0fe1b57cbc929cbb70)  # 3.1.1
set(ROC_PIN_rmw_dds_common_src             2e3ebf31850a8b05430fb44230ead2d566b8ff1d)  # 3.1.1
set(ROC_PIN_rmw_cyclonedds_src             b70b71b0816fbe88c579782ec8756dae40af220a)
set(ROC_PIN_libstatistics_collector_src    150e1b0e1fbf920a97e4319f98eaf02be27fa892)  # 1.7.4

# roc_declare(<name> <repository>)
# FetchContent_Declare for the pinned commit of <name>, or for ROC_ROS_TAG.
function(roc_declare name repository)
  if(ROC_ROS_TAG STREQUAL "pinned")
    if(NOT DEFINED ROC_PIN_${name})
      message(FATAL_ERROR "[ROC] no pinned commit for ${name} in cmake/roc_upstream.cmake")
    endif()
    string(REGEX REPLACE "\\.git$" "" _base "${repository}")
    FetchContent_Declare(${name}
      URL "${_base}/archive/${ROC_PIN_${name}}.tar.gz"
      DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
  else()
    FetchContent_Declare(${name}
      GIT_REPOSITORY ${repository}
      GIT_TAG        ${ROC_ROS_TAG}
      GIT_SHALLOW    TRUE)
  endif()
endfunction()
