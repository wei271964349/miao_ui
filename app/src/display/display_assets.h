#ifndef AD1X_DISPLAY_ASSETS_H
#define AD1X_DISPLAY_ASSETS_H

#include "display_config.h"
#if AD1X_DISPLAY_ONLY
#if AD1X_DISPLAY_USE_HUFF565
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_HUFF565
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/huff565/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/huff565/widgets.bin"
#include "resources/huff565/picture_index.h"
#elif AD1X_DISPLAY_USE_FAST565
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_FAST565
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/fast565/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/fast565/widgets.bin"
#include "resources/fast565/picture_index.h"
#elif AD1X_DISPLAY_USE_DEFLATE
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_DEFLATE
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/deflate/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/deflate/widgets.bin"
#include "resources/deflate/picture_index.h"
#elif AD1X_DISPLAY_USE_PREDICT565
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_PREDICT565
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/predict565/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/predict565/widgets.bin"
#include "resources/predict565/picture_index.h"
#elif AD1X_DISPLAY_USE_JPEG
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_JPEG
#if AD1X_DISPLAY_JPEG_444 && AD1X_DISPLAY_JPEG_QUALITY == 55
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/jpeg_q55_444/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/jpeg_q55_444/widgets.bin"
#include "resources/jpeg_q55_444/picture_index.h"
#elif AD1X_DISPLAY_JPEG_QUALITY == 35
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/jpeg_q35/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/jpeg_q35/widgets.bin"
#include "resources/jpeg_q35/picture_index.h"
#elif AD1X_DISPLAY_JPEG_QUALITY == 55
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/jpeg_q55/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/jpeg_q55/widgets.bin"
#include "resources/jpeg_q55/picture_index.h"
#elif AD1X_DISPLAY_JPEG_QUALITY == 70
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/jpeg/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/jpeg/widgets.bin"
#include "resources/jpeg/picture_index.h"
#else
#error AD1X_DISPLAY_JPEG_QUALITY must be 35, 55, or 70
#endif
#elif AD1X_DISPLAY_USE_WEBP
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_WEBP
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/webp/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/webp/widgets.bin"
#include "resources/webp/picture_index.h"
#elif AD1X_DISPLAY_USE_INDEXED256
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_INDEXED256
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/indexed256/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/indexed256/widgets.bin"
#include "resources/indexed256/picture_index.h"
#elif AD1X_DISPLAY_USE_INDEXED128
#define DISPLAY_SELECTED_CODEC DISPLAY_CODEC_INDEXED128
#define DISPLAY_PICTURE_BINARY "app/src/display/resources/indexed128/pictures.bin"
#define DISPLAY_WIDGET_BINARY "app/src/display/resources/indexed128/widgets.bin"
#include "resources/indexed128/picture_index.h"
#endif

#if DISPLAY_ASSET_CODEC != DISPLAY_SELECTED_CODEC
#error The installed pictures do not match the selected codec
#endif
#if defined(DISPLAY_ASSET_JPEG_QUALITY) && DISPLAY_ASSET_JPEG_QUALITY != AD1X_DISPLAY_JPEG_QUALITY
#error The installed JPEG pictures do not match the selected quality
#endif
#endif
#endif
