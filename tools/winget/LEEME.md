# Manifiestos de winget

Copia de los manifiestos que se envían al repositorio comunitario
[microsoft/winget-pkgs](https://github.com/microsoft/winget-pkgs). Una vez aceptados:

```powershell
winget install DonatellaTech.IbanascaPDFLab
```

## En cada versión nueva

1. Publicar el release `vX.Y.Z` con `IbanascaPDFLab-X.Y.Z-win64.exe`.
2. Copiar la carpeta de la versión anterior a `manifests/d/DonatellaTech/IbanascaPDFLab/X.Y.Z/`
   y cambiar en los cuatro archivos `PackageVersion`, `DisplayVersion`, `ReleaseDate`,
   `InstallerUrl`, `ReleaseNotesUrl` e `InstallerSha256`
   (en MSYS2: `sha256sum instalador/IbanascaPDFLab-X.Y.Z-win64.exe`).
3. Comprobar en Windows: `winget validate --manifest <carpeta>` y
   `winget install --manifest <carpeta>` (requiere `winget settings --enable LocalManifestFiles`
   en una consola de administrador).
4. Enviar la carpeta a microsoft/winget-pkgs con un pull request (un paquete por pull request).

## Notas

- El instalador es NSIS (CPack): se instala en silencio con `/S` y pide permisos de
  administrador (`Scope: machine`).
- Desde 1.2.1 el programa se registra en Windows con la clave fija `IbanascaPDFLab`
  (`ProductCode`). Las versiones hasta 1.2.0 usaban la versión en la clave; el instalador
  las desinstala (`tools/nsis/migrar_versiones.nsh`).
- `Architecture: x64` se declara a mano: el ejecutable del instalador NSIS es de 32 bits,
  pero instala el programa de 64 bits.
