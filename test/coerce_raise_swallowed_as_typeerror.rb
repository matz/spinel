class Q; def coerce(o) = raise(ArgumentError, "nope"); end
q = Q.new
p((1 + q rescue [$!.class, $!.message]))
p((1.5 * q rescue [$!.class, $!.message]))
p((1 - q rescue [$!.class, $!.message]))
p((1 < q rescue [$!.class, $!.message]))
p((2 <=> q rescue [$!.class, $!.message]))
