// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

function ConfirmUninstall(const WithSettings: Boolean; var DeleteChecked: Boolean): Boolean;
var
  Form: TSetupForm;
  Text: TNewStaticText;
  CheckBox: TNewCheckBox;
  YesButton, NoButton: TNewButton;
  YesCaption, NoCaption: String;
  Bottom: Integer;
begin
  DeleteChecked := False;
  Form := CreateCustomForm(ScaleX(400), ScaleY(120), True, True);
  try
    Form.ClientWidth := ScaleX(400);
    Form.Caption := FmtMessage(SetupMessage(msgUninstallAppFullTitle), ['{#AppName}']);

    Text := TNewStaticText.Create(Form);
    Text.Parent := Form;
    Text.Left := ScaleX(16);
    Text.Top := ScaleY(16);
    Text.Width := Form.ClientWidth - ScaleX(32);
    Text.WordWrap := True;
    Text.AutoSize := True;
    Text.Caption := FmtMessage(SetupMessage(msgConfirmUninstall), ['{#AppName}']);
    Bottom := Text.Top + Text.Height;

    CheckBox := nil;
    if WithSettings then
    begin
      CheckBox := TNewCheckBox.Create(Form);
      CheckBox.Parent := Form;
      CheckBox.Left := ScaleX(16);
      CheckBox.Top := Bottom + ScaleY(12);
      CheckBox.Width := Form.ClientWidth - ScaleX(32);
      CheckBox.Height := ScaleY(20);
      CheckBox.Caption := CustomMessage('DeleteSettings');
      Bottom := CheckBox.Top + CheckBox.Height;
    end;

    Form.ClientHeight := Bottom + ScaleY(20 + 23 + 10);

    YesCaption := SetupMessage(msgButtonYes);
    NoCaption := SetupMessage(msgButtonNo);
    StringChangeEx(YesCaption, '&', '', True);
    StringChangeEx(NoCaption, '&', '', True);
    YesButton := TNewButton.Create(Form);
    YesButton.Parent := Form;
    YesButton.Caption := YesCaption;
    NoButton := TNewButton.Create(Form);
    NoButton.Parent := Form;
    NoButton.Caption := NoCaption;
    NoButton.Width := Form.CalculateButtonWidth([YesButton.Caption, NoButton.Caption]);
    NoButton.Height := ScaleY(23);
    NoButton.Left := Form.ClientWidth - NoButton.Width - ScaleX(10);
    NoButton.Top := Form.ClientHeight - ScaleY(23 + 10);
    NoButton.ModalResult := mrNo;
    NoButton.Default := True;
    NoButton.Cancel := True;
    YesButton.Width := NoButton.Width;
    YesButton.Height := NoButton.Height;
    YesButton.Left := NoButton.Left - YesButton.Width - ScaleX(6);
    YesButton.Top := NoButton.Top;
    YesButton.ModalResult := mrYes;

    Form.ActiveControl := NoButton;

    Result := Form.ShowModal() = mrYes;
    if Result and (CheckBox <> nil) then
      DeleteChecked := CheckBox.Checked;
  finally
    Form.Free();
  end;
end;
