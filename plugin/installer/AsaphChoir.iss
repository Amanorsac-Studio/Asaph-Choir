; Double-click installer: app, VST3 plugin, then a check on the user's own PC.
; Build: iscc /DStage=<folder with the built files> plugin\installer\AsaphChoir.iss
[Setup]
AppId={{6E0B3C55-6D8E-4C0E-9A43-2F1B7C2A9D10}
AppName=Asaph Choir
AppVersion=0.1.0
AppPublisher=Aquarii Audio
DefaultDirName={autopf}\Aquarii Audio\Asaph Choir
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#Stage}
OutputBaseFilename=Install Asaph Choir
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Asaph Choir

[Messages]
WelcomeLabel2=This installs the Asaph Choir app and the plugin for Studio One.%n%nPlease close Studio One first.
FinishedLabel=Asaph Choir is installed. Keep the first box ticked: it checks that the plugin works on this PC.

[InstallDelete]
; Earlier hand-made copies, including the inner file or the whole zip folder copied by mistake.
Type: filesandordirs; Name: "{commoncf64}\VST3\Asaph Choir.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\Asaph Choir\Asaph Choir.vst3"

[Files]
Source: "{#Stage}\Asaph Choir.vst3\*"; DestDir: "{commoncf64}\VST3\Asaph Choir.vst3"; Flags: recursesubdirs ignoreversion
Source: "{#Stage}\Asaph Choir.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Stage}\Check Asaph Choir.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Stage}\Voices\*"; DestDir: "{app}\Voices"; Flags: ignoreversion
; The singers come separately (they are real people, and this build is public): a voice file lying
; next to the installer is picked up, and one installed earlier stays.
Source: "{src}\*.asaphvoices"; DestDir: "{app}\Voices"; Flags: external skipifsourcedoesntexist ignoreversion
; ... or beside the folder the installer itself was unzipped to, or in Downloads.
Source: "{src}\..\*.asaphvoices"; DestDir: "{app}\Voices"; Flags: external skipifsourcedoesntexist ignoreversion
Source: "{src}\..\Asaph Voices\*.asaphvoices"; DestDir: "{app}\Voices"; Flags: external skipifsourcedoesntexist ignoreversion
Source: "{%USERPROFILE}\Downloads\*.asaphvoices"; DestDir: "{app}\Voices"; Flags: external skipifsourcedoesntexist ignoreversion
Source: "{%USERPROFILE}\Downloads\Asaph Voices\*.asaphvoices"; DestDir: "{app}\Voices"; Flags: external skipifsourcedoesntexist ignoreversion
; ... or still in the folder that "Extract All" makes from "Asaph Voices.zip".
Source: "{src}\Asaph Voices\*.asaphvoices"; DestDir: "{app}\Voices"; Flags: external skipifsourcedoesntexist ignoreversion
Source: "{#Stage}\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autodesktop}\Asaph Choir"; Filename: "{app}\Asaph Choir.exe"
Name: "{autoprograms}\Asaph Choir"; Filename: "{app}\Asaph Choir.exe"
Name: "{autoprograms}\Check Asaph Choir"; Filename: "{app}\Check Asaph Choir.exe"

[Run]
Filename: "{app}\Check Asaph Choir.exe"; Description: "Check the plugin works on this PC"; Flags: postinstall nowait skipifsilent runasoriginaluser
Filename: "{app}\Asaph Choir.exe"; Description: "Open the Asaph Choir app"; Flags: postinstall nowait skipifsilent unchecked runasoriginaluser
