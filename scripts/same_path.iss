// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

const
  CSTR_EQUAL = 2;

function CompareStringOrdinal(First: String; FirstLength: Integer; Second: String; SecondLength, IgnoreCase: Integer): Integer;
  external 'CompareStringOrdinal@kernel32.dll stdcall';

// CompareText knows only A to Z, and AnsiLowercase turns characters outside the ANSI code page into question marks.
function IsSamePath(const First, Second: String): Boolean;
begin
  Result := CompareStringOrdinal(First, Length(First), Second, Length(Second), 1) = CSTR_EQUAL;
end;

function IsRunValueFor(Value: String; const ExePath: String): Boolean;
var
  Rest: String;
begin
  Value := Trim(Value);

  if Copy(Value, 1, 1) = '"' then
    Delete(Value, 1, 1);

  Result := IsSamePath(Copy(Value, 1, Length(ExePath)), ExePath);

  if Result then
  begin
    Rest := Copy(Value, Length(ExePath) + 1, 1);
    Result := (Rest = '') or (Rest = '"') or (Rest = ' ');
  end;
end;
