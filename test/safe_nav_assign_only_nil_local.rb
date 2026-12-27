# The value of `x&.a = s` where the local x only ever holds nil: nil, and the
# writer does not run.
K = Struct.new(:a)
none = nil
s = +"s"
r = (none&.a = s)
p r
r = (none&.a = s) || +"d"
r << "1"
p r, s
p (none&.a = s)&.<<("!")&.<<("?"), s
none&.a = s
p s
