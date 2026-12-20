# Deletes the .gcda counter files under DIR so a coverage run starts from zero.
# Usage: cmake -DDIR=<build dir> -P CleanCoverageData.cmake
file(GLOB_RECURSE IB_GCDA_FILES "${DIR}/*.gcda")
if(IB_GCDA_FILES)
    file(REMOVE ${IB_GCDA_FILES})
endif()
