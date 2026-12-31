; Instalador para Inno Setup 6.3 o posterior. No se ha compilado todavia: hace falta
; instalar Inno Setup (https://jrsoftware.org).
;
;   .\armar.ps1
;   ISCC.exe /DVersion=0.4.0 /DOrigen=C:\dev\new-obs-build\distribucion\Transmision-0.4.0 transmision.iss
;   .\armar.ps1 -Instalador <el .exe que salga>      (escribe version.json)
;
; Se instala para el usuario, sin pedir permisos de administrador: asi las
; actualizaciones se ponen solas al cerrar el programa.

#ifndef Version
  #error Falta /DVersion=x.y.z
#endif
#ifndef Origen
  #error Falta /DOrigen=carpeta armada por armar.ps1
#endif

[Setup]
AppId={{6F1C2B8E-3A57-4C0D-9C2E-7B9D4E1A5C31}
AppName=Transmisión
AppVersion={#Version}
DefaultDirName={autopf}\Transmision
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.18363
OutputBaseFilename=Transmision-{#Version}-instalador
UninstallDisplayIcon={app}\bin\64bit\transmision.exe
LicenseFile={#Origen}\licencias\GPL-2.0.txt
Compression=lzma2
SolidCompression=yes
CloseApplications=no
WizardStyle=modern

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "escritorio"; Description: "{cm:CreateDesktopIcon}"

[InstallDelete]
; Lo de la versión anterior, para que no queden bibliotecas mezcladas. Solo el programa.
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\core"
Type: filesandordirs; Name: "{app}\data"

[Files]
Source: "{#Origen}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion; Excludes: "Abrir Transmision.bat,LEEME.txt"

[Icons]
Name: "{autoprograms}\Transmisión"; Filename: "{app}\bin\64bit\transmision.exe"; WorkingDir: "{app}\bin\64bit"
Name: "{autodesktop}\Transmisión"; Filename: "{app}\bin\64bit\transmision.exe"; WorkingDir: "{app}\bin\64bit"; Tasks: escritorio

[Run]
Filename: "{app}\bin\64bit\transmision.exe"; Description: "Abrir Transmisión"; Flags: nowait postinstall skipifsilent

[Code]
const
  Abierto = 'TransmisionAbierta';

// Al actualizar, el programa acaba de cerrarse: se le da medio minuto.
function EsperarCierre(): Boolean;
var
  I: Integer;
begin
  I := 0;
  while CheckForMutexes(Abierto) and (I < 60) do
  begin
    Sleep(500);
    I := I + 1;
  end;
  Result := not CheckForMutexes(Abierto);
end;

function InitializeSetup(): Boolean;
begin
  Result := EsperarCierre();
  if not Result then
    SuppressibleMsgBox('Transmisión está abierto. Ciérralo y vuelve a ejecutar el instalador.', mbError, MB_OK, IDOK);
end;

function InitializeUninstall(): Boolean;
begin
  Result := not CheckForMutexes(Abierto);
  if not Result then
    SuppressibleMsgBox('Transmisión está abierto. Ciérralo antes de desinstalar.', mbError, MB_OK, IDOK);
end;

// Se guarda este instalador para poder volver a esta versión desde el programa.
procedure CurStepChanged(CurStep: TSetupStep);
var
  Carpeta, Destino: String;
begin
  if CurStep <> ssPostInstall then
    exit;
  Carpeta := ExpandConstant('{userappdata}\Transmision\actualizaciones');
  Destino := Carpeta + '\Transmision-{#Version}-instalador.exe';
  ForceDirectories(Carpeta);
  if CompareText(ExpandConstant('{srcexe}'), Destino) <> 0 then
  begin
    CopyFile(ExpandConstant('{srcexe}'), Destino, False);
    DeleteFile(Destino + '.sha256');
  end;
  // La huella con la que el programa comprueba este instalador antes de volver a él. Si la
  // anotó al descargarlo, se conserva aquella.
  if not FileExists(Destino + '.sha256') then
    SaveStringToFile(Destino + '.sha256', GetSHA256OfFile(Destino), False);
end;

// Los datos solo se borran si se pide expresamente; en silencio, nunca.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if (CurUninstallStep = usPostUninstall) and not UninstallSilent() then
    if MsgBox('¿Borrar también tus proyectos, ajustes, himnos y Biblias de este PC?' + #13#10 +
              'No se puede deshacer.', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
      DelTree(ExpandConstant('{userappdata}\Transmision'), True, True, True);
end;
