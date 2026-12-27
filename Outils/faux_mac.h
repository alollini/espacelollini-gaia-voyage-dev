/* la boîte à outils de Mac OS 9, réduite à ce que Gaia appelle (essai_enchainement.c) */
#ifndef FAUX_MAC
#define FAUX_MAC
#include <stdarg.h>
#include <stdbool.h>
#define pascal
typedef char *Ptr; typedef char **Handle; typedef unsigned char Str255[256]; typedef const unsigned char *ConstStr255Param; typedef short OSErr; typedef unsigned long OSType; typedef long Size; typedef unsigned char Boolean;
typedef long LONGINT; typedef void *UniversalProcPtr; typedef void *ProcPtr; typedef void *ConnectionID; typedef unsigned char SymClass;
typedef struct { short top, left, bottom, right; } Rect; typedef struct { short v, h; } Point;
typedef struct { Ptr baseAddr; short rowBytes; Rect bounds; short pixelSize; } PixMap, BitMap, *PixMapPtr, **PixMapHandle;
typedef struct Port { BitMap portBits; Rect portRect; PixMapPtr pmp; } *GrafPtr, *CGrafPtr, *GWorldPtr, *WindowPtr;
typedef struct { PixMapHandle gdPMap; Rect gdRect; } GDevice, *GDPtr, **GDHandle;
typedef struct { Rect contrlRect; short valeur; int id; char titre[260]; } ControlRecord, *ControlPtr, **ControlHandle;
typedef struct { short what; long message; Point where; short modifiers; } EventRecord;
typedef struct { short year, month, day, hour, minute, second, dayOfWeek; } DateTimeRec;
typedef struct { unsigned short red, green, blue; } RGBColor;
typedef struct { OSType fdType, fdCreator; } FInfo; typedef union { struct { void *ioCompletion; unsigned char *ioNamePtr; short ioVRefNum, ioFDirIndex; signed char ioFlAttrib; FInfo ioFlFndrInfo; long ioDirID; } hFileInfo; } CInfoPBRec;
OSErr FindFolder(short, OSType, Boolean, short *, LONGINT *); OSErr PBGetCatInfoSync(CInfoPBRec *); OSErr GetSharedLibrary(const unsigned char *, OSType, int, ConnectionID *, Ptr *, unsigned char *);
typedef long **RgnHandle, **PicHandle; typedef struct { Rect srcRect; long hRes, vRes; short version, reserved1; long reserved2; } OpenCPicParams;
struct Qd { struct { Rect bounds; } screenBits; }; extern struct Qd qd;
enum { noErr = 0, everyEvent = -1, updateEvt = 6, mouseDown = 1, keyDown = 3, autoKey = 5, charCodeMask = 255, cmdKey = 256, inSysWindow = 2, inContent = 3, inDrag = 4, inGoAway = 6, noGrowDocProc = 4, plainDBox = 2, checkBoxProc = 1, pushButProc = 0,
    blackColor = 33, whiteColor = 30, srcCopy = 0, srcOr = 1, kCStackBased = 1, kM68kISA = 0, mDownMask = 2, keyDownMask = 8, autoKeyMask = 32 };
#define RIEN(n) static inline void n() { }
RIEN(HideMenuBar_) RIEN(PaintOval) RIEN(FrameOval) RIEN(OpenRgn) RIEN(CloseRgn) RIEN(UnionRgn) RIEN(DiffRgn) RIEN(InvertRgn) RIEN(PaintRgn) RIEN(PenNormal) RIEN(PenSize) RIEN(FrameRoundRect) RIEN(EraseRect) RIEN(TextFont) RIEN(TextSize)
RIEN(TextMode) RIEN(TextFace) RIEN(LineTo) RIEN(InitCursor) RIEN(HideCursor) RIEN(ShowCursor) RIEN(BeginUpdate) RIEN(EndUpdate) RIEN(DrawControls) RIEN(SystemClick) RIEN(DragWindow) RIEN(GlobalToLocal) RIEN(InsetRect) RIEN(ClipRect)
RIEN(ClosePicture) RIEN(DrawPicture) RIEN(HNoPurge) RIEN(MoveHHi) RIEN(HLock) RIEN(RectRgn) RIEN(DisposeRgn)
GDHandle GetMainDevice(void); void SetRect(Rect *, short, short, short, short); void OffsetRect(Rect *, short, short); OSErr NewGWorld(GWorldPtr *, short, const Rect *, void *, void *, long); void DisposeGWorld(GWorldPtr); PixMapHandle GetGWorldPixMap(GWorldPtr);
char *GetPixBaseAddr(PixMapHandle); int LockPixels(PixMapHandle); void GetGWorld(CGrafPtr *, GDHandle *); void SetGWorld(CGrafPtr, GDHandle); void SetPort(GrafPtr); void GetPort(GrafPtr *); void ForeColor(long); void BackColor(long); void RGBForeColor(const RGBColor *);
void PaintRect(const Rect *); void CopyBits(const BitMap *, const BitMap *, const Rect *, const Rect *, short, void *); void MoveTo(short, short); void DrawString(const unsigned char *); short StringWidth(const unsigned char *); long TickCount(void);
WindowPtr NewCWindow(void *, const Rect *, const unsigned char *, int, int, WindowPtr, int, long); void DisposeWindow(WindowPtr); void SizeWindow(WindowPtr, short, short, int); void MoveWindow(WindowPtr, short, short, int); void ShowWindow(WindowPtr); ControlHandle NewControl(WindowPtr, const Rect *, const unsigned char *, int, short, short, short, short, long);
short GetControlValue(ControlHandle); void SetControlValue(ControlHandle, short); int WaitNextEvent(int, EventRecord *, long, void *); void FlushEvents(int, int); short FindWindow(Point, WindowPtr *); short FindControl(Point, WindowPtr, ControlHandle *);
short TrackControl(ControlHandle, Point, void *); int TrackGoAway(WindowPtr, Point); void GetDateTime(unsigned long *); void SecondsToDate(unsigned long, DateTimeRec *); void Delay(long, LONGINT *); void BlockMoveData(const void *, void *, long);
Handle Get1Resource(long, short); long GetHandleSize(Handle); UniversalProcPtr NewRoutineDescriptor(ProcPtr, long, int); long CallUniversalProc(UniversalProcPtr, long, ...); RgnHandle NewRgn(void); PicHandle OpenCPicture(const OpenCPicParams *);
#endif
