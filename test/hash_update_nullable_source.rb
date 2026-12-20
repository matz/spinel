# The source is still an Integer-valued table. Preserve its nil bit on
# conflicts and misses when the receiver has boxed values.
src = {1 => 1, 2 => 2, 3 => 3}
src[1] = [1][5]
src[2] = [2][5]
h = {1 => 42, 4 => "mixed"}
h.update(src) { |k, o, v| p v; v }
p h

s = {"one" => 1, "two" => 2, "three" => 3}
s["one"] = [1][5]
s["two"] = [2][5]
target = {"one" => 42, "four" => "mixed"}
target.merge!(s)
p target
