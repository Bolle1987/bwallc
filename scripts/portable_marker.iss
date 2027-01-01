// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

var
  MarkerUnreadable: Boolean;

function IsPortableInstall: Boolean; forward;

function MarkerAttributes(Name: String): Cardinal;
  external 'GetFileAttributesW@kernel32.dll stdcall';
function MarkerCreateFile(Name: String; Access, Sharing: Cardinal; Security: NativeInt; Creation, Flags: Cardinal; Template: THandle): THandle;
  external 'CreateFileW@kernel32.dll stdcall';
function WriteMarkerBytes(Handle: THandle; Data: AnsiString; Count: Cardinal; var Written: Cardinal; Overlapped: NativeInt): Integer;
  external 'WriteFile@kernel32.dll stdcall';
function MarkerTickCount: Cardinal;
  external 'GetTickCount@kernel32.dll stdcall';

function PortableMarkerPath: String;
begin
  Result := ExpandConstant('{app}\portable.dat');
end;

function IsOwnLine(const Line: AnsiString): Boolean;
begin
  Result := (CompareText(Line, LINE_FIXED) = 0) or (CompareText(Line, LINE_MOVING) = 0);
end;

procedure LogMarkerError(const Action, Path: String; Error: Cardinal);
begin
  Log('Could not ' + Action + ' ' + Path + ': ' + IntToStr(Error) + ' ' + SysErrorMessage(Error));
end;

function LoadMarker(const Path: String; Access: Cardinal; var Content: AnsiString): Boolean;
var
  Handle: THandle;
  Started, Error: Cardinal;
begin
  Started := MarkerTickCount;
  repeat
    Error := 0;
    Handle := MarkerCreateFile(Path, Access, 1, 0, 3, $80, 0);
    if Handle = -1 then
      Error := DLLGetLastError
    else
      CloseHandle(Handle);
    Result := (Error = 0) and LoadStringFromFile(Path, Content);
    if Result then
      Exit;
    if ((Error <> 0) and (Error <> 5) and (Error <> 32) and (Error <> 33)) or
       (MarkerTickCount - Started >= 5000) then
    begin
      LogMarkerError('read', Path, Error);
      Exit;
    end;
    Sleep(50);
  until False;
end;

function ReadMarker(const Path: String; var Others: AnsiString; var HasOwn: Boolean): Boolean;
var
  Content, Line: AnsiString;
  I, Start: Integer;
begin
  Others := '';
  HasOwn := False;
  Result := LoadMarker(Path, $80000000, Content);
  if not Result then
    Exit;
  if Copy(Content, 1, 3) = #$EF#$BB#$BF then
    Delete(Content, 1, 3);
  Content := Content + #10;
  Start := 1;
  for I := 1 to Length(Content) do
    if Content[I] = #10 then
    begin
      Line := Copy(Content, Start, I - Start);
      if (Length(Line) > 0) and (Line[Length(Line)] = #13) then
        Delete(Line, Length(Line), 1);
      if IsOwnLine(Line) then
        HasOwn := True
      else if Line <> '' then
        Others := Others + Line + #13#10;
      Start := I + 1;
    end;
end;

// An unreadable file counts as portable, so no uninstaller is written; SetMarkerLine then fails.
function IsPortableMarker(const Path: String): Boolean;
var
  Others: AnsiString;
  HasOwn: Boolean;
begin
  Result := FileExists(Path);
  if not Result or MarkerUnreadable then
    Exit;
  if ReadMarker(Path, Others, HasOwn) then
    Result := not HasOwn
  else
    MarkerUnreadable := True;
end;

function CanPreselectPortable(const Path: String; var IsPortable: Boolean): Boolean;
begin
  repeat
    MarkerUnreadable := False;
    IsPortable := IsPortableMarker(Path);
    Result := not MarkerUnreadable;
    if Result or WizardSilent then
      Exit;
  until MsgBox(FmtMessage(CustomMessage('MarkerFailed'), [Path]), mbError, MB_RETRYCANCEL) <> IDRETRY;
  WizardForm.NextButton.Enabled := False;
end;

function AcquireMarkerLock(const Path: String): THandle;
var
  Started, Error: Cardinal;
begin
  Started := MarkerTickCount;
  repeat
    Result := MarkerCreateFile(Path + '.lock', $C0010000, 0, 0, 1, $04000080, 0);
    if Result <> -1 then
      Exit;
    Error := DLLGetLastError;
    if (Error = 80) or (Error = 183) then
    begin
      Result := MarkerCreateFile(Path + '.lock', $80000000, 0, 0, 3, $80, 0);
      if Result <> -1 then
        Exit;
      Error := DLLGetLastError;
    end;
    if ((Error <> 2) and (Error <> 5) and (Error <> 32) and (Error <> 33)) or
       (MarkerTickCount - Started >= 5000) then
    begin
      LogMarkerError('lock', Path, Error);
      Exit;
    end;
    Sleep(50);
  until False;
end;

// Called before anything is replaced: '' or the message why portable.dat cannot be changed.
function MarkerProblem: String;
var
  Path: String;
  Content: AnsiString;
  Lock: THandle;
  IsChanging, IsReady: Boolean;
begin
  Path := PortableMarkerPath;
  MarkerUnreadable := False;
  IsChanging := IsPortableInstall <> IsPortableMarker(Path);
  IsReady := not MarkerUnreadable;
  if IsReady and IsChanging and FileExists(Path) and (MarkerAttributes(Path) and 1 <> 0) then
  begin
    Log(Path + ' is read-only');
    IsReady := False;
  end;
  if IsReady and IsChanging and DirExists(ExtractFileDir(Path)) then
  begin
    Lock := AcquireMarkerLock(Path);
    IsReady := Lock <> -1;
    if IsReady then
    begin
      // DELETE access: replacing the file needs it
      IsReady := not FileExists(Path) or LoadMarker(Path, $80010000, Content);
      CloseHandle(Lock);
    end;
  end;
  if IsReady then
    Result := ''
  else
    Result := FmtMessage(CustomMessage('MarkerFailed'), [Path]);
end;

function SetMarkerLineUnlocked(const Path, Own: String): Boolean;
var
  Others: AnsiString;
  Tmp: String;
  Handle: THandle;
  Attempt, Written, Error: Cardinal;
  HasOwn: Boolean;
begin
  if FileExists(Path) then
  begin
    Result := ReadMarker(Path, Others, HasOwn);
    if not Result or (HasOwn = (Own <> '')) then
      Exit;
  end;
  if Own <> '' then
    Others := Others + Own + #13#10;
  Result := False;
  Attempt := 0;
  repeat
    Tmp := AddBackslash(ExtractFileDir(Path)) + '{#AppNameShort}-portable.dat.' + IntToStr(Attempt) + '.tmp';
    Handle := MarkerCreateFile(Tmp, $40000000, 0, 0, 1, $80, 0);
    if Handle <> -1 then Break;
    Error := DLLGetLastError;
    if (Error <> 80) and (Error <> 183) then
    begin
      LogMarkerError('create', Tmp, Error);
      Exit;
    end;
    Inc(Attempt);
  until False;
  try
    Result := Length(Others) = 0;
    if not Result then
    begin
      Result := (WriteMarkerBytes(Handle, Others, Length(Others), Written, 0) <> 0) and
        (Written = Length(Others));
      if not Result then
        LogMarkerError('write', Tmp, DLLGetLastError);
    end;
  finally
    CloseHandle(Handle);
  end;
  if Result then
  begin
    Result := MoveFileExW(Tmp, Path, MOVEFILE_REPLACE_EXISTING or MOVEFILE_WRITE_THROUGH) <> 0;
    if not Result then
      LogMarkerError('replace', Path, DLLGetLastError);
  end;
  if not Result then
    DeleteFile(Tmp);
end;

function SetMarkerLine(const Path, Line: String): Boolean;
var
  Lock: THandle;
begin
  try
    if MarkerUnreadable then
      RaiseException(FmtMessage(CustomMessage('MarkerFailed'), [Path]));
    Lock := AcquireMarkerLock(Path);
    if Lock = -1 then
      RaiseException(FmtMessage(CustomMessage('MarkerFailed'), [Path]));
    try
      Result := SetMarkerLineUnlocked(Path, Line);
    finally
      CloseHandle(Lock);
    end;
    if not Result then
      RaiseException(FmtMessage(CustomMessage('MarkerFailed'), [Path]));
  except
    MarkerWriteFailed := True;
    if IsUninstaller then
      RaiseException(GetExceptionMessage);
    Log(GetExceptionMessage);
    Result := False;
  end;
end;

<event('CurPageChanged')>
procedure ShowMarkerFailure(CurPageID: Integer);
var
  Delta: Integer;
begin
  if (CurPageID <> wpFinished) or not MarkerWriteFailed then
    Exit;

  WizardForm.FinishedHeadingLabel.Caption := SetupMessage(msgErrorTitle);
  if WizardForm.YesRadio.Visible then
    WizardForm.FinishedLabel.Caption := CustomMessage('MarkerUnchanged') + #13#10#13#10 + WizardForm.FinishedLabel.Caption
  else
    WizardForm.FinishedLabel.Caption := CustomMessage('MarkerUnchanged');
  Delta := WizardForm.AdjustLabelHeight(WizardForm.FinishedLabel);
  if WizardForm.YesRadio.Visible then
  begin
    WizardForm.YesRadio.Top := WizardForm.YesRadio.Top + Delta;
    WizardForm.NoRadio.Top := WizardForm.NoRadio.Top + Delta;
  end;
end;

procedure MakePortable(const Path: String);
begin
  if not IsPortableMarker(Path) or MarkerUnreadable then
    SetMarkerLine(Path, '');
end;
