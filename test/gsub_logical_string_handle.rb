# Bound logical-handle receiver in block gsub!.
gs = "aba".dup
p((gs || "x").gsub!(/a/) { gs.length; "z" })
p gs
