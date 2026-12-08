# Microsoft Visual C++ generated build script - Do not modify

PROJ = SCBWIN
DEBUG = 0
PROGTYPE = 0
CALLER = 
ARGS = 
DLLS = 
D_RCDEFINES = -d_DEBUG
R_RCDEFINES = -dNDEBUG
ORIGIN = MSVC
ORIGIN_VER = 1.00
PROJPATH = C:\PROJECTS\SCB\
USEMFC = 0
CC = cl
CPP = cl
CXX = cl
CCREATEPCHFLAG = 
CPPCREATEPCHFLAG = 
CUSEPCHFLAG = 
CPPUSEPCHFLAG = 
FIRSTC = AES.C       
FIRSTCPP =             
RC = rc
CFLAGS_D_WEXE = /nologo /G2 /Zp1 /W3 /AL /Od /D "_DEBUG" /D "SCB_WIN16" /GA /Zi
CFLAGS_R_WEXE = /nologo /G2 /Zp1 /W3 /AL /Ox /D "NDEBUG" /D "SCB_WIN16" /GA /Gs
LFLAGS_D_WEXE = /NOLOGO /NOD /NOE /ALIGN:16 /ONERROR:NOEXE /CO
LFLAGS_R_WEXE = /NOLOGO /NOD /NOE /ALIGN:16 /ONERROR:NOEXE
LIBS_D_WEXE = oldnames libw commdlg toolhelp llibcew
LIBS_R_WEXE = oldnames libw commdlg toolhelp llibcew
RCFLAGS = /NOLOGO
RESFLAGS = /NOLOGO  -t
RUNFLAGS = 
DEFFILE = SCBWIN.DEF
OBJS_EXT = 
LIBS_EXT = 
!if "$(DEBUG)" == "1"
CFLAGS = $(CFLAGS_D_WEXE)
LFLAGS = $(LFLAGS_D_WEXE)
LIBS = $(LIBS_D_WEXE)
MAPFILE = nul
RCDEFINES = $(D_RCDEFINES)
!else
CFLAGS = $(CFLAGS_R_WEXE)
LFLAGS = $(LFLAGS_R_WEXE)
LIBS = $(LIBS_R_WEXE)
MAPFILE = nul
RCDEFINES = $(R_RCDEFINES)
!endif
!if [if exist MSVC.BND del MSVC.BND]
!endif
SBRS = AES.SBR \
		HMAP.SBR \
		SCBCORE.SBR \
		SCBMEM.SBR \
		SCBWIN.SBR \
		SHA256.SBR


AES_DEP = c:\projects\scb\aes.h \
	c:\projects\scb\scbtypes.h


HMAP_DEP = c:\projects\scb\hmap.h \
	c:\projects\scb\scbtypes.h


SCBCORE_DEP = c:\projects\scb\aes.h \
	c:\projects\scb\scbtypes.h \
	c:\projects\scb\sha256.h \
	c:\projects\scb\hmap.h \
	c:\projects\scb\scbcore.h


SCBMEM_DEP = c:\projects\scb\scbtypes.h


SCBWIN_DEP = c:\projects\scb\scbwin.h \
	c:\projects\scb\scbcore.h \
	c:\projects\scb\scbtypes.h \
	c:\projects\scb\sha256.h


SHA256_DEP = c:\projects\scb\sha256.h \
	c:\projects\scb\scbtypes.h


SCBWIN_RCDEP = c:\projects\scb\scbwin.h \
	c:\projects\scb\scbwin.ico


all:	$(PROJ).EXE

AES.OBJ:	AES.C $(AES_DEP)
	$(CC) $(CFLAGS) $(CCREATEPCHFLAG) /c AES.C

HMAP.OBJ:	HMAP.C $(HMAP_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c HMAP.C

SCBCORE.OBJ:	SCBCORE.C $(SCBCORE_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c SCBCORE.C

SCBMEM.OBJ:	SCBMEM.C $(SCBMEM_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c SCBMEM.C

SCBWIN.OBJ:	SCBWIN.C $(SCBWIN_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c SCBWIN.C

SHA256.OBJ:	SHA256.C $(SHA256_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c SHA256.C

SCBWIN.RES:	SCBWIN.RC $(SCBWIN_RCDEP)
	$(RC) $(RCFLAGS) $(RCDEFINES) -r SCBWIN.RC


$(PROJ).EXE::	SCBWIN.RES

$(PROJ).EXE::	AES.OBJ HMAP.OBJ SCBCORE.OBJ SCBMEM.OBJ SCBWIN.OBJ SHA256.OBJ $(OBJS_EXT) $(DEFFILE)
	echo >NUL @<<$(PROJ).CRF
AES.OBJ +
HMAP.OBJ +
SCBCORE.OBJ +
SCBMEM.OBJ +
SCBWIN.OBJ +
SHA256.OBJ +
$(OBJS_EXT)
$(PROJ).EXE
$(MAPFILE)
c:\msvc\lib\+
c:\msvc\mfc\lib\+
$(LIBS)
$(DEFFILE);
<<
	link $(LFLAGS) @$(PROJ).CRF
	$(RC) $(RESFLAGS) SCBWIN.RES $@
	@copy $(PROJ).CRF MSVC.BND

$(PROJ).EXE::	SCBWIN.RES
	if not exist MSVC.BND 	$(RC) $(RESFLAGS) SCBWIN.RES $@

run: $(PROJ).EXE
	$(PROJ) $(RUNFLAGS)


$(PROJ).BSC: $(SBRS)
	bscmake @<<
/o$@ $(SBRS)
<<
