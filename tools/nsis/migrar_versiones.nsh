; Ibanasca PDF Lab — se incluye en el instalador de Windows (CPack/NSIS) antes de copiar
; los archivos. Hasta la versión 1.2.0, cada versión se registraba en Windows con una
; clave propia ("IbanascaPDFLab 1.2.0"), por lo que una actualización dejaba la entrada
; anterior en «Aplicaciones». Desde 1.2.1 la clave es siempre "IbanascaPDFLab".
; Este bloque busca esas claves antiguas, ejecuta su desinstalador en silencio y borra
; la entrada. Los ajustes del usuario (%APPDATA%) no se tocan.

StrCpy $R5 0
ibz_mig_buscar:
  EnumRegKey $R6 HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall" $R5
  StrCmp $R6 "" ibz_mig_fin
  StrCpy $R7 $R6 15
  StrCmp $R7 "IbanascaPDFLab " 0 ibz_mig_siguiente

  ReadRegStr $R8 HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\$R6" "UninstallString"
  ; quitar las comillas que rodean la ruta
  StrCpy $R9 $R8 1 0
  StrCmp $R9 '"' 0 +2
    StrCpy $R8 $R8 "" 1
  StrCpy $R9 $R8 1 -1
  StrCmp $R9 '"' 0 +2
    StrCpy $R8 $R8 -1
  IfFileExists "$R8" 0 ibz_mig_borrar_clave
  StrCpy $R9 $R8 -14            ; carpeta: quita "\Uninstall.exe"
  ExecWait '"$R8" /S _?=$R9'    ; el desinstalador antiguo, sin ventanas
  Delete "$R8"

ibz_mig_borrar_clave:
  ; se borra aunque el desinstalador haya fallado, para no repetir el bucle
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\$R6"
  DeleteRegKey HKLM "Software\DonatellaTech\$R6"
  Goto ibz_mig_buscar           ; la lista se corrió: mismo índice

ibz_mig_siguiente:
  IntOp $R5 $R5 + 1
  Goto ibz_mig_buscar

ibz_mig_fin:
SetOutPath "$INSTDIR"           ; el desinstalador antiguo pudo borrar la carpeta
