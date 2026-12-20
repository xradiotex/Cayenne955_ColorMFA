// Reference image storage (LittleFS + JPEGDEC) for the test skeleton.
#pragma once
#include <stdint.h>

bool refsInit();
bool refsReady();
int refCount();
int refFind(const char *stem);
const char *refFile(int idx);
const char *refTitle(int idx);
bool refDraw(int idx);  // decodes 320x480 JPEG straight into the canvas
