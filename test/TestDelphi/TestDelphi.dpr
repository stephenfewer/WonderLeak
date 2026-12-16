program TestDelphi;

{$APPTYPE CONSOLE}

uses
  test in 'test.pas';

{$R *.res}

begin
  RunTests();
  ExitCode := 0; // EXITCODE_SUCCESS
end.
