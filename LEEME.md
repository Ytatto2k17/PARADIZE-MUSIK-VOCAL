# PARADIZE MUSIK VOCAL - fase 1 (version 0.1)

## Obtener el VST3
Crea un repositorio NUEVO en GitHub (no el del EQ) y sube todo, incluida la carpeta .github.
Pestana Actions > "Compilar VST3 Windows" > descarga PARADIZE-MUSIK-VOCAL-VST3.
Copia el .vst3 en C:\Program Files\Common Files\VST3.

## Incluido
Cadena: Gate > EQ (corte de graves + 4 controles) > De-Esser > Compresor con mezcla paralela >
Saturacion > Delay > Reverb > Limitador. Bypass global y por modulo, 5 presets, medidores,
escala 30-100 %.

## Pendiente
Afinacion, coros, armonias, doubler, excitador, enhancer, otros compresores, tipos de reverb y
delay, sincronizacion con el tempo, asistente AI, visualizadores, reordenar modulos,
diseno final de la propuesta visual, instalador y manual.

## Limitaciones
- El limitador controla el pico de muestra, no True Peak.
- La saturacion no usa sobremuestreo: con Drive alto puede haber aliasing.
- Las fuentes Audiowide, Oxanium y Exo 2 solo se ven si estan instaladas en Windows.
- Los presets son puntos de partida sin ajuste de oido.

## Pruebas
Probado: tests/test_vocal.cpp (motor propio). Sin probar: reverb, compilacion JUCE, interfaz y DAW.
