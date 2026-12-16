# A boxed value stored into a typed hash a method receives as a parameter
# widens the caller's hash, as a value of a known other class does

# a value read out of a poly-valued hash
def collect(out, src) = src.each { |k, v| out[k] = v }
h = {"a" => 1}
collect(h, {"b" => "str", "c" => 2})
p h

# an element of a general array
def fill(h, src)
  i = 0
  while i < src.length
    h["k#{i}"] = src[i]
    i += 1
  end
end
g = {"x" => 1}
fill(g, [1, "z", 2.5, nil])
p g

# an Integer-keyed hash of Strings
def put_all(h, vals) = vals.each_with_index { |v, i| h[i] = v }
s = {0 => "zero"}
put_all(s, ["a", :b, 3])
p s

# the hash an attr_reader answers
class Holder
  attr_reader :h
  def initialize = @h = {"a" => 1}
end
def into(obj, src) = src.each { |k, v| obj[k] = v }
ho = Holder.new
into(ho.h, {"b" => 2, "c" => [1]})
p ho.h

# values that are all Integers at run time still read back as Integers
t = {"n" => 0}
collect(t, {"m" => 5})
p t["n"] + t["m"]
