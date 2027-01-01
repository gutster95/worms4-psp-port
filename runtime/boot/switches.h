#ifndef SWITCHES_H
#define SWITCHES_H
/* The files beside the program that switch something for tests. The release (tools/run/build_release.sh) knows none of them, only log.txt, clock.txt and fps.txt. */
#ifdef RELEASE
#define test_open(name) ((void)(name), (SceUID)-1)
#else
#define test_open(name) sceIoOpen(name, PSP_O_RDONLY, 0)
#endif
#endif
