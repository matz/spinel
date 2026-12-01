# format pads Infinity and NaN to the width and puts the `+` or space flag's
# sign before them, as CRuby does.
inf = Float::INFINITY
p format("%+f", inf)
p format("% f", inf)
p format("%8f", inf)
p format("%-6f|", -inf)
p format("%+f", Float::NAN)
p format("%08.2f", inf)
p format("%+e", -inf)
p format("% g|%-5g|", Float::NAN, inf)
p "%10.3f" % [inf]
p format("%f", inf)
