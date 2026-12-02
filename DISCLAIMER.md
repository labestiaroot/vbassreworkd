# Disclaimer & Risk Notice / Deslinde de Responsabilidad (`REWORKD v3.00`)

> [!CAUTION]
> **UNTESTED ON PHYSICAL HARDWARE (`UNTESTED LIVE`) — READ THIS ENTIRE DOCUMENT BEFORE BUILDING OR FLASHING.**
>
> **NO PROBADO EN HARDWARE FÍSICO (`UNTESTED LIVE`) — LEE ESTE DOCUMENTO COMPLETO ANTES DE COMPILAR O FLASHEAR.**

---

## English — Full Legal Disclaimer

### 1. Experimental & Untested Hardware Status
`REWORKD v3.00` (`vbassreworkd`) is an experimental, community-developed firmware modification for the Korg Volca Bass. While the firmware has passed C11 host simulation and ARM Cortex-M3 binary emulation, **it has NOT been flashed onto or verified on a physical Korg Volca Bass unit**. Hardware-level behaviors—including FSK `SYNC IN` flashing tolerances, Flash erase/write cycles, analog switch clicks/pops, DAC/PWM summing, and `PSoC 1` I2C timing—have **not** been tested on real silicon.

### 2. "AS IS" Provision Without Warranty (MIT License)
Pursuant to [`LICENSE`](./LICENSE), the software, source code, build scripts, and resulting firmware binaries/audio files are provided **"AS IS"**, **WITHOUT WARRANTY OF ANY KIND**, express or implied, including but not limited to the warranties of merchantability, fitness for a particular purpose, non-infringement, or compatibility with any hardware revision.

### 3. Explicit Hardware, Bricking, Audio & Warranty Risks
Flashing unofficial firmware to an embedded synthesizer carries serious, irreversible risks, including but not limited to:
- **Permanent Bricking:** An interrupted FSK transfer, CRC failure, power loss, Flash corruption, or firmware defect may render your Korg Volca Bass permanently inoperable and unrecoverable without specialized hardware programming tools (e.g., SWD/JTAG) or PCB replacement.
- **Hardware Damage:** Unintended register configurations, oscillator/filter control anomalies, or power-management faults could damage electronic components.
- **Speaker, Transducer & Hearing Damage:** The FSK firmware update `.wav` signal consists of high-amplitude, high-frequency digital audio pulses. **NEVER play firmware `.wav` files through speakers, studio monitors, or headphones.** Doing so can permanently destroy audio transducers or cause hearing injury.
- **Voided Warranty:** Modifying or flashing unofficial firmware will void any remaining manufacturer warranty.

### 4. Complete Release of Liability
**In no event shall the authors, maintainers, or contributors of `vbassreworkd` / `REWORKD` be liable for any claim, damages, or other liability**—whether in an action of contract, tort, negligence, or otherwise—arising from, out of, or in connection with the software, firmware, documentation, or flashing process, **including permanent hardware damage, bricking, loss of presets/data, audio equipment damage, or personal injury**. Anyone who builds, flashes, or uses this firmware does so **100% at their own sole risk and responsibility**.

### 5. Independence & No Redistribution of Proprietary ROMs (BYO-ROM)
This is an independent community engineering project. It is **not affiliated with, endorsed by, sponsored by, or supported by Korg Inc.** in any way. "Korg" and "Volca Bass" are trademarks of Korg Inc. This repository contains **zero proprietary Korg firmware binaries or ROMs**; users must legally obtain the official Korg Volca Bass `v1.02` update directly from Korg Support (`BYO-ROM`) to build patched images locally.

---

## Español — Renuncia Legal y Deslinde Total de Responsabilidad

### 1. Estado Experimental y Sin Pruebas en Hardware Físico (`UNTESTED LIVE`)
`REWORKD v3.00` (`vbassreworkd`) es una modificación de firmware experimental desarrollada por la comunidad para el Korg Volca Bass. Aunque el firmware superó pruebas en simulación C11 y emulación binaria ARM Cortex-M3, **AÚN NO HA SIDO FLASHEADO NI PROBADO EN UN VOLCA BASS FÍSICO**. Aspectos reales del hardware—como la tolerancia del flasheo FSK por `SYNC IN`, ciclos reales de borrado/escritura en Flash, clics/pops en conmutadores analógicos, respuesta real del filtro/VCOs o tiempos I2C del `PSoC 1`—**no** han sido verificados en una unidad real.

### 2. Provisión "TAL CUAL" ("AS IS") sin Garantías (Licencia MIT)
De acuerdo con [`LICENSE`](./LICENSE), el software, código fuente, scripts de compilación y los archivos binarios o de audio resultantes se entregan **"TAL CUAL" ("AS IS")**, **SIN GARANTÍAS DE NINGÚN TIPO**, ni expresas ni implícitas, incluyendo sin limitación garantías de comerciabilidad, idoneidad para un propósito particular o compatibilidad con revisiones de hardware.

### 3. Riesgos Explícitos de Brickeo, Hardware, Audio y Garantía
Flashear firmware no oficial en un sintetizador conlleva riesgos graves e irreversibles:
- **Brickeo Permanente:** Una interrupción en la transferencia FSK, error de CRC, caída de alimentación, corrupción de Flash o fallo del firmware puede dejar tu Korg Volca Bass **permanentemente inutilizable (brickeado)** e irrecuperable sin programadores de hardware dedicados (SWD/JTAG) o reemplazo de placa.
- **Daños en el Hardware:** Fallos de control en registros o periféricos podrían dañar componentes electrónicos de la unidad.
- **Daños en Parlantes, Auriculares y Audición:** El archivo `.wav` de actualización FSK contiene pulsos digitales de alta amplitud y frecuencia. **NUNCA reproduzcas archivos `.wav` de firmware por altavoces, monitores ni auriculares**, ya que pueden destruir transductores o provocar lesiones auditivas.
- **Pérdida de Garantía:** Instalar firmware no oficial anula cualquier garantía del fabricante.

### 4. Deslinde Total de Responsabilidad
**En ningún caso los autores, mantenedores o contribuidores de `vbassreworkd` / `REWORKD` serán responsables por reclamo, daño u obligación alguna**—ya sea por contrato, agravio, negligencia o cualquier otra figura—que surja de o en conexión con el software, firmware, documentación o proceso de flasheo, **incluyendo daño permanente de hardware, brickeo, pérdida de patrones/datos, daños en equipos de audio o lesiones personales**. Quien compile, flashee o utilice este firmware lo hace **100% bajo su propia cuenta, riesgo y exclusiva responsabilidad**.

### 5. Proyecto Independiente sin Redistribución de ROMs (BYO-ROM)
Este es un proyecto independiente de ingeniería comunitaria y **no tiene afiliación, respaldo, patrocinio ni soporte de Korg Inc.** Este repositorio **no distribuye binarios ni ROMs propietarias de Korg**; el usuario debe obtener el actualizador oficial Korg Volca Bass `v1.02` directamente desde el soporte oficial de Korg (`BYO-ROM`) para compilar su imagen localmente.
