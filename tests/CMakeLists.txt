qt_add_executable(tst_mjpegparser tst_mjpegparser.cpp)
target_link_libraries(tst_mjpegparser PRIVATE ipcam_core Qt6::Test)
add_test(NAME tst_mjpegparser COMMAND tst_mjpegparser)

qt_add_executable(tst_cameraconfig tst_cameraconfig.cpp)
target_link_libraries(tst_cameraconfig PRIVATE ipcam_core Qt6::Test)
add_test(NAME tst_cameraconfig COMMAND tst_cameraconfig)

qt_add_executable(tst_onvifclient tst_onvifclient.cpp)
target_link_libraries(tst_onvifclient PRIVATE ipcam_core Qt6::Test)
add_test(NAME tst_onvifclient COMMAND tst_onvifclient)

qt_add_executable(tst_ptzcontroller tst_ptzcontroller.cpp)
target_link_libraries(tst_ptzcontroller PRIVATE ipcam_core Qt6::Test)
add_test(NAME tst_ptzcontroller COMMAND tst_ptzcontroller)

qt_add_executable(tst_telegramcommand tst_telegramcommand.cpp)
target_link_libraries(tst_telegramcommand PRIVATE ipcam_core Qt6::Test)
add_test(NAME tst_telegramcommand COMMAND tst_telegramcommand)

qt_add_executable(tst_motiondetector tst_motiondetector.cpp)
target_link_libraries(tst_motiondetector PRIVATE ipcam_core Qt6::Test)
add_test(NAME tst_motiondetector COMMAND tst_motiondetector)

qt_add_executable(tst_resolution tst_resolution.cpp)
target_link_libraries(tst_resolution PRIVATE ipcam_core Qt6::Test)
add_test(NAME tst_resolution COMMAND tst_resolution)
