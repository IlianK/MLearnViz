cmake_minimum_required(VERSION 3.16)

project(LearnViz VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)

# Data and algorithms (Qt Core only), shared by the app and the tests
set(CORE_SOURCES
    dataset.cpp
    dataset.h
    metrics.cpp
    metrics.h
    learners/learner.cpp
    learners/learner.h
    learners/learnerregistry.cpp
    learners/learnerregistry.h
    learners/linearmodel.cpp
    learners/linearmodel.h
    learners/linearregression.cpp
    learners/linearregression.h
    learners/logisticregression.cpp
    learners/logisticregression.h
    learners/tree.cpp
    learners/tree.h
    learners/treelearner.cpp
    learners/treelearner.h
    learners/randomforest.cpp
    learners/randomforest.h
    learners/gradientboosting.cpp
    learners/gradientboosting.h
    learners/kmeans.cpp
    learners/kmeans.h
    learners/dbscan.cpp
    learners/dbscan.h
)

set(PROJECT_SOURCES
    main.cpp
    mainwindow.cpp
    mainwindow.h
    plotview.cpp
    plotview.h
    chartview.cpp
    chartview.h
    parampanel.cpp
    parampanel.h
    raceview.cpp
    raceview.h
    sweeprunner.cpp
    sweeprunner.h
    codeview.cpp
    codeview.h
    codedrawer.cpp
    codedrawer.h
    ${CORE_SOURCES}
    resources/resource.qrc
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(LearnViz MANUAL_FINALIZATION ${PROJECT_SOURCES})
else()
    add_executable(LearnViz ${PROJECT_SOURCES})
endif()

target_include_directories(LearnViz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(LearnViz PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)

set_target_properties(LearnViz PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(LearnViz)
endif()

# --- Tests: cmake --build <dir> && ctest --test-dir <dir> --output-on-failure ---
option(LEARNVIZ_BUILD_TESTS "Build the algorithm correctness tests" ON)
if(LEARNVIZ_BUILD_TESTS)
    enable_testing()
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)
    add_executable(tst_learners tests/tst_learners.cpp ${CORE_SOURCES})
    target_include_directories(tst_learners PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tst_learners PRIVATE
        Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME tst_learners COMMAND tst_learners)
endif()
