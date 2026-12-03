# Disclaimer & Risk Notice / Deslinde de Responsabilidad (`REWORKD v2.0` — "Volca Bass mk2")

> [!CAUTION]
> **FIRST LIVE HARDWARE TESTED (`BETA / WIP`) — NO WARRANTY — READ THIS ENTIRE DOCUMENT BEFORE BUILDING OR FLASHING.**
>
> **PRIMERAS PRUEBAS EN HARDWARE REAL (`BETA / WIP`) — SIN GARANTÍA — LEE ESTE DOCUMENTO COMPLETO ANTES DE COMPILAR O FLASHEAR.**

---

## English — Full Legal Disclaimer

### 1. Beta / Work-in-Progress Status (`First Live Hardware Tested`)
`REWORKD v2.0` ("**Volca Bass mk2**", `vbassreworkd`) is a community-developed **Beta / WIP** firmware modification for the Korg Volca Bass, released as a single rolling `v2.0` (`2.00` header) branch receiving continuous updates. While FSK flashing (`SYNC IN`), `POWER + REC` verification (`2.00` / `P0.08`), Global Menu `Steps 1..16`, sequencer playback, the 16-key touch strip, the Arpeggiator, and touch `Poly3` have undergone initial verification on a physical Korg Volca Bass, **external MIDI DIN workflows, `Multi-3Ch`, Dual ADSR, `LFO 2.0`, `Program Change`, and `CC 118` Flash commits remain `Pending Live MIDI Test`** (verified only in C11 simulation and ARM Cortex-M3 emulation). Uncovered hardware defects, analog anomalies, or Flash faults may still exist.

### 2. "AS IS" Provision Without Warranty (MIT License)
Pursuant to [`LICENSE`](./LICENSE), the software, source code, build scripts, and resulting firmware binaries/audio files are provided **"AS IS"**, **WITHOUT WARRANTY OF ANY KIND**, express or implied, including but not limited to the warranties of merchantability, fitness for a particular purpose, non-infringement, or compatibility with any hardware revision.

### 3. Explicit Hardware, Bricking, Audio & Warranty Risks
Flashing unofficial Beta firmware to an embedded synthesizer carries serious, irreversible risks, including but not limited to:
- **Permanent Bricking:** An interrupted FSK transfer, CRC failure, power loss, Flash corruption, or firmware defect may render your Korg Volca Bass permanently inoperable and unrecoverable without specialized hardware programming tools (e.g., SWD/JTAG) or PCB replacement.
- **Loss of Patterns / Data:** Updating firmware, toggling Global Settings, or testing Beta Flash save features (`CC 118`) may alter or erase stored user patterns.
- **Hardware Damage:** Unintended register configurations, oscillator/filter control anomalies, or power-management faults could damage electronic components.
- **Speaker, Transducer & Hearing Damage:** The FSK firmware update `.wav` signal consists of high-amplitude, high-frequency digital audio pulses. **NEVER play firmware `.wav` files through speakers, studio monitors, or headphones.** Doing so can permanently destroy audio transducers or cause hearing injury.
- **Voided Warranty:** Modifying or flashing unofficial firmware will void any remaining manufacturer warranty.

### 4. Complete Release of Liability
**In no event shall the authors, maintainers, or contributors of `vbassreworkd` / `REWORKD` be liable for any claim, damages, or other liability**—whether in an action of contract, tort, negligence, or otherwise—arising from, out of, or in connection with the software, firmware, documentation, or flashing process, **including permanent hardware damage, bricking, loss of presets/patterns/data, audio equipment damage, or personal injury**. Anyone who builds, flashes, or uses this firmware does so **100% at their own sole risk and responsibility**.

### 5. Independence, Zero Proprietary Binaries in Git & Release Assets (BYO-ROM)
This is an independent community engineering project. It is **not affiliated with, endorsed by, sponsored by, or supported by Korg Inc.** in any way. "Korg" and "Volca Bass" are trademarks of Korg Inc. The git source repository itself contains **zero proprietary Korg binaries or ROMs** (clean-room source code and patcher only); users building from source must legally obtain the official Korg Volca Bass `v1.02` update directly from Korg Support (`BYO-ROM`). Any pre-built `.wav` firmware release asset attached on GitHub Releases is an unofficial community modification built on Korg `v1.02` for personal and educational use only, completely unaffiliated with Korg Inc., and **will be removed promptly upon rights-holder request**.

---

## Español — Renuncia Legal y Deslinde Total de Responsabilidad

### 1. Estado Beta / En Desarrollo (`First Live Hardware Tested`)
`REWORKD v2.0` ("**Volca Bass mk2**", `vbassreworkd`) es una modificación de firmware comunitaria en estado **Beta / WIP**, mantenida bajo una versión continua `v2.0` (cabecera `2.00`). Aunque el flasheo FSK (`SYNC IN`), la verificación `POWER + REC` (`2.00` / `P0.08`), el Menú Global `Steps 1..16`, el secuenciador, el teclado táctil de 16 teclas, el Arpegiador y `Poly3` táctil han sido probados en una unidad física Korg Volca Bass, **las funciones de MIDI DIN externo, `Multi-3Ch`, Dual ADSR, `LFO 2.0`, `Program Change` y guardado Flash `CC 118` siguen pendientes de prueba en hardware físico (`Pending Live MIDI Test`)** (verificadas solo en simulación C11 y emulación ARM Cortex-M3). Aún pueden existir defectos no detectados.

### 2. Provisión "TAL CUAL" ("AS IS") sin Garantías (Licencia MIT)
De acuerdo con [`LICENSE`](./LICENSE), el software, código fuente, scripts de compilación y los archivos binarios o de audio resultantes se entregan **"TAL CUAL" ("AS IS")**, **SIN GARANTÍAS DE NINGÚN TIPO**, ni expresas ni implícitas, incluyendo sin limitación garantías de comerciabilidad, idoneidad para un propósito particular o compatibilidad con revisiones de hardware.

### 3. Riesgos Explícitos de Brickeo, Hardware, Audio y Garantía
Flashear firmware no oficial en un sintetizador conlleva riesgos graves e irreversibles:
- **Brickeo Permanente:** Una interrupción en la transferencia FSK, error de CRC, caída de alimentación, corrupción de Flash o fallo del firmware puede dejar tu Korg Volca Bass **permanentemente inutilizable (brickeado)** e irrecuperable sin programadores de hardware dedicados (SWD/JTAG) o reemplazo de placa.
- **Pérdida de Patrones y Datos:** Actualizar el firmware o utilizar funciones Beta de guardado en Flash puede alterar o borrar patrones de usuario.
- **Daños en el Hardware:** Fallos de control en registros o periféricos podrían dañar componentes electrónicos de la unidad.
- **Daños en Parlantes, Auriculares y Audición:** El archivo `.wav` de actualización FSK contiene pulsos digitales de alta amplitud y frecuencia. **NUNCA reproduzcas archivos `.wav` de firmware por altavoces, monitores ni auriculares**, ya que pueden destruir transductores o provocar lesiones auditivas.
- **Pérdida de Garantía:** Instalar firmware no oficial anula cualquier garantía del fabricante.

### 4. Deslinde Total de Responsabilidad
**En ningún caso los autores, mantenedores o contribuidores de `vbassreworkd` / `REWORKD` serán responsables por reclamo, daño u obligación alguna**—ya sea por contrato, agravio, negligencia o cualquier otra figura—que surja de o en conexión con el software, firmware, documentación o proceso de flasheo, **incluyendo daño permanente de hardware, brickeo, pérdida de patrones/datos, daños en equipos de audio o lesiones personales**. Quien compile, flashee o utilice este firmware lo hace **100% bajo su propia cuenta, riesgo y exclusiva responsabilidad**.

### 5. Proyecto Independiente, Cero Binarios Propietarios en Git y Assets de Release (BYO-ROM)
Este es un proyecto independiente de ingeniería comunitaria y **no tiene afiliación, respaldo, patrocinio ni soporte de Korg Inc.** de ninguna manera. "Korg" y "Volca Bass" son marcas comerciales de Korg Inc. El repositorio git en sí contiene **cero binarios o ROMs propietarias de Korg** (únicamente código fuente *clean-room* y parcheador); quienes compilen desde fuente deben obtener legalmente la actualización oficial Korg Volca Bass `v1.02` directamente desde el soporte oficial de Korg (`BYO-ROM`). Cualquier archivo `.wav` precompilado adjunto en GitHub Releases es una modificación comunitaria no oficial construida sobre Korg `v1.02` para uso exclusivamente personal y educativo, completamente ajena a Korg Inc., y **será retirada de inmediato ante solicitud del titular de los derechos**.
