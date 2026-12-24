#pragma once
/* Desktop adapter for ROMs with the owned native port2 mouse feature. */
void DoomNativeMouseBeforeFrame(void);
int DoomNativeMouseEvent(const void *event);
int DoomNativeMouseMotion(double x,double y);
void DoomNativeMouseReset(void);
void DoomNativeMouseSuspended(int suspended);
int DoomNativeMousePort(void);
int DoomNativeMouseCaptured(void);
