#ifndef WINDOW_VIDEO_H
#define WINDOW_VIDEO_H

void window_video_show(const char *filename, void (*callback)(void));

/**
 * For automated tests: what a click on a video does, on to what follows it
 */
void window_video_test_skip(void);

#endif // WINDOW_VIDEO_H
