# Microsoft Visual C++ generated build script - Do not modify

PROJ = SCBCLI
DEBUG = 0
PROGTYPE = 6
CALLER = 
ARGS = 
DLLS = 
D_RCDEFINES = -d_DEBUG
R_RCDEFINES = -dNDEBUG
ORIGIN = MSVC
ORIGIN_VER = 1.00
PROJPATH = C:\PROJECTS\SCB\CLI\
USEMFC = 0
CC = cl
CPP = cl
CXX = cl
CCREATEPCHFLAG = 
CPPCREATEPCHFLAG = 
CUSEPCHFLAG = 
CPPUSEPCHFLAG = 
FIRSTC = ..\AES.C    
FIRSTCPP =             
RC = rc
CFLAGS_D_DEXE = /nologo /W3 /G2 /Gs /Zi /D_DEBUG /Od /AL /D_DOS /Fd"SCBCLI.PDB"
CFLAGS_R_DEXE = /nologo /W3 /G2 /Gs /DNDEBUG /Ox /AL /D_DOS
LFLAGS_D_DEXE = /NOLOGO /ONERROR:NOEXE /NOI /NOE /CO /STACK:8192
LFLAGS_R_DEXE = /NOLOGO /ONERROR:NOEXE /NOI /NOE /STACK:8192
LIBS_D_DEXE = oldnames llibce
LIBS_R_DEXE = oldnames llibce
RCFLAGS = /nologo
RESFLAGS = /nologo
RUNFLAGS = 
OBJS_EXT = 
LIBS_EXT = 
!if "$(DEBUG)" == "1"
CFLAGS = $(CFLAGS_D_DEXE)
LFLAGS = $(LFLAGS_D_DEXE)
LIBS = $(LIBS_D_DEXE)
MAPFILE = nul
RCDEFINES = $(D_RCDEFINES)
!else
CFLAGS = $(CFLAGS_R_DEXE)
LFLAGS = $(LFLAGS_R_DEXE)
LIBS = $(LIBS_R_DEXE)
MAPFILE = nul
RCDEFINES = $(R_RCDEFINES)
!endif
!if [if exist MSVC.BND del MSVC.BND]
!endif
SBRS = AES.SBR \
		HMAP.SBR \
		SCBCLI.SBR \
		SCBCORE.SBR \
		SCBMEM.SBR \
		SHA256.SBR


AES_DEP = c:\projects\scb\aes.h \
	c:\projects\scb\scbtypes.h


HMAP_DEP = c:\projects\scb\hmap.h \
	c:\projects\scb\scbtypes.h


SCBCLI_DEP = c:\projects\scb\scbcore.h \
	c:\projects\scb\scbtypes.h


SCBCORE_DEP = c:\projects\scb\aes.h \
	c:\projects\scb\scbtypes.h \
	c:\projects\scb\sha256.h \
	c:\projects\scb\hmap.h \
	c:\projects\scb\scbcore.h


SCBMEM_DEP = c:\projects\scb\scbtypes.h


SHA256_DEP = c:\projects\scb\sha256.h \
	c:\projects\scb\scbtypes.h


all:	$(PROJ).EXE

AES.OBJ:	..\AES.C $(AES_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c ..\AES.C

HMAP.OBJ:	..\HMAP.C $(HMAP_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c ..\HMAP.C

SCBCLI.OBJ:	..\SCBCLI.C $(SCBCLI_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c ..\SCBCLI.C

SCBCORE.OBJ:	..\SCBCORE.C $(SCBCORE_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c ..\SCBCORE.C

SCBMEM.OBJ:	..\SCBMEM.C $(SCBMEM_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c ..\SCBMEM.C

SHA256.OBJ:	..\SHA256.C $(SHA256_DEP)
	$(CC) $(CFLAGS) $(CUSEPCHFLAG) /c ..\SHA256.C

$(PROJ).EXE::	AES.OBJ HMAP.OBJ SCBCLI.OBJ SCBCORE.OBJ SCBMEM.OBJ SHA256.OBJ $(OBJS_EXT) $(DEFFILE)
	echo >NUL @<<$(PROJ).CRF
AES.OBJ +
HMAP.OBJ +
SCBCLI.OBJ +
SCBCORE.OBJ +
SCBMEM.OBJ +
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

run: $(PROJ).EXE
	$(PROJ) $(RUNFLAGS)


$(PROJ).BSC: $(SBRS)
	bscmake @<<
/o$@ $(SBRS)
<<
