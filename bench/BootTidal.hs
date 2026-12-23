:set -fno-warn-orphans -Wno-type-defaults -XMultiParamTypeClasses -XOverloadedStrings
:set prompt ""

import Sound.Tidal.Boot
import qualified System.Environment

default (Rational, Integer, Double, Pattern String)

-- The editor asks for the place in the code of every note, to light it up.
-- The latency is the one mkOscMap uses, so that both get the same times.
lightsWanted <- System.Environment.lookupEnv "SLOP2_LIGHTS"
let lights = [(superdirtTarget {oName = "editor", oPort = 57121, oBusPort = Nothing, oLatency = 0.05, oHandshake = False}, [OSCContext "/lights"]) | lightsWanted == Just "1"]
tidalInst <- mkTidalWith (mkOscMap ++ lights) defaultConfig

instance Tidally where tidal = tidalInst

:set prompt "tidal> "
:set prompt-cont ""
writeFile "/tmp/tidal-ready" ""
