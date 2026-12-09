# CMake generated Testfile for 
# Source directory: /home/joe/candinista
# Build directory: /home/joe/candinista
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test([=[core_sensor]=] "/home/joe/candinista/test_core" "-p" "/core/sensor")
set_tests_properties([=[core_sensor]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/joe/candinista/CMakeLists.txt;109;add_test;/home/joe/candinista/CMakeLists.txt;0;")
add_test([=[core_interpolation]=] "/home/joe/candinista/test_core" "-p" "/core/interpolation")
set_tests_properties([=[core_interpolation]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/joe/candinista/CMakeLists.txt;109;add_test;/home/joe/candinista/CMakeLists.txt;0;")
add_test([=[core_registers]=] "/home/joe/candinista/test_core" "-p" "/core/registers")
set_tests_properties([=[core_registers]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/joe/candinista/CMakeLists.txt;109;add_test;/home/joe/candinista/CMakeLists.txt;0;")
add_test([=[core_mask]=] "/home/joe/candinista/test_core" "-p" "/core/mask")
set_tests_properties([=[core_mask]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/joe/candinista/CMakeLists.txt;109;add_test;/home/joe/candinista/CMakeLists.txt;0;")
add_test([=[core_can_frame]=] "/home/joe/candinista/test_core" "-p" "/core/can_frame")
set_tests_properties([=[core_can_frame]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/joe/candinista/CMakeLists.txt;109;add_test;/home/joe/candinista/CMakeLists.txt;0;")
