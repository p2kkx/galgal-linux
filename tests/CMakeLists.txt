# Tests use plain string literals for brevity.
remove_definitions(-DQT_NO_CAST_FROM_ASCII -DQT_NO_CAST_TO_ASCII)

function(galgal_test name)
    ecm_add_test(${name}.cpp TEST_NAME ${name} LINK_LIBRARIES galgalcore Qt6::Test ${ARGN})
endfunction()

galgal_test(tst_mediadates)
galgal_test(tst_database)
galgal_test(tst_scanner)
target_compile_definitions(tst_scanner PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
galgal_test(tst_thumbnails)
target_compile_definitions(tst_thumbnails PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
galgal_test(tst_sections KF6::I18n)
galgal_test(tst_gridmodel galgalapp KF6::I18n)
galgal_test(tst_gridrows galgalapp KF6::I18n)
galgal_test(tst_rotation PkgConfig::EXIV2)
target_compile_options(tst_rotation PRIVATE -fexceptions)
