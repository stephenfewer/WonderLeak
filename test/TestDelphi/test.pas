unit test;

interface

procedure RunTests();

implementation

// Set profile_only as we dont have any command line support to return 
// the testcase count or invoke individual testcases.
// 
// [TEST-CONFIG-BEGIN] @option=profile_only [TEST-CONFIG-END]

// Note: We have to use @line=none as our symbol support TDS only gives relative paths and MAP does not give source files.

procedure Delphi_GetMem_Free();
begin
  var
    p: pointer;

    // [TEST-BEGIN] @name="Delphi_GetMem_Free" @type="Borland Heap" @line=none @sz=8 @falsepositive [TEST-END]
  GetMem(p, 8);

  FreeMemory(p);
end;

procedure Delphi_GetMem_NoFree();
begin
  var
    p: pointer;

    // [TEST-BEGIN] @name="Delphi_GetMem_NoFree" @type="Borland Heap" @line=none @sz=16 [TEST-END]
  GetMem(p, 16);
end;

procedure Delphi_ReallocMem_Free();
begin
  var
    p: pointer;

    // [TEST-BEGIN] @name="Delphi_ReallocMem_Free" @type="Borland Heap" @line=none @sz=32 @falsepositive [TEST-END]
  GetMem(p, 32);

  // [TEST-BEGIN] @name="Delphi_ReallocMem_Free" @type="Borland Heap" @line=none @sz=64 @falsepositive [TEST-END]
  ReallocMem(p, 64);

  FreeMemory(p);
end;

procedure Delphi_ReallocMem_NoFree();
begin
  var
    p: pointer;

    // [TEST-BEGIN] @name="Delphi_ReallocMem_NoFree" @type="Borland Heap" @line=none @sz=128 @falsepositive [TEST-END]
  GetMem(p, 128);

  // [TEST-BEGIN] @name="Delphi_ReallocMem_NoFree" @type="Borland Heap" @line=none @sz=256 [TEST-END]
  ReallocMem(p, 256);

end;

procedure RunTests();
begin
  Delphi_GetMem_Free();
  Delphi_GetMem_NoFree();
  Delphi_ReallocMem_Free();
  Delphi_ReallocMem_NoFree();
end;

end.
