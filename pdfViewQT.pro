QT += widgets
CONFIG += c++11
greaterThan(QT_MAJOR_VERSION, 5): CONFIG += c++17

win32: LIBS += -luser32
msvc: QMAKE_CXXFLAGS += /utf-8

SOURCES += \
    main.cpp \
    pdfpreviewwidget.cpp \
    viewpage.cpp

HEADERS += \
    pdfpreviewwidget.h \
    viewpage.h

FORMS += viewpage.ui

CONFIG(debug, debug|release) {
    DESTDIR = $$OUT_PWD/bin/debug
} else {
    DESTDIR = $$OUT_PWD/bin/release
}

# Stage just the viewer for the target Qt kit, next to the Qt executable.
win32:equals(QT_ARCH, x86_64) {
    previewPlatform = win-x64-single
    previewName = PreView.exe
} else:linux:equals(QT_ARCH, x86_64) {
    previewPlatform = linux-x64-single
    previewName = PreView
} else:linux:contains(QT_ARCH, ^(arm64|aarch64)$) {
    previewPlatform = linux-arm64-single
    previewName = PreView
}

!isEmpty(previewPlatform) {
    previewRelativeDir = Libs/pdfView/$$previewPlatform
    previewSource = $$PWD/$$previewRelativeDir/$$previewName
    previewDestinationDir = $$DESTDIR/$$previewRelativeDir
    previewDestination = $$previewDestinationDir/$$previewName

    # Source-only builds remain usable with the system PDF viewer.
    exists($$previewSource):!equals(previewSource, $$previewDestination) {
        !mkpath($$previewDestinationDir): error(Cannot create $$previewDestinationDir)
        stage_preview.target = $$previewDestination
        stage_preview.depends = $$previewSource
        stage_preview.commands = $$QMAKE_COPY \
            $$shell_quote($$shell_path($$previewSource)) \
            $$shell_quote($$shell_path($$previewDestination))
        QMAKE_EXTRA_TARGETS += stage_preview
        PRE_TARGETDEPS += $$previewDestination
    }
}
