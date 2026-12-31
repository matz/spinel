require_relative "initfloat"
GC.start
p InitFloat::HALF, 1.0 / InitFloat::ZERO, InitFloat::INF, InitFloat::NAN_VALUE.nan?
