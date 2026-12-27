# A search of an Integer, Float or String Array, or of a Hash's values, for a
# value of another kind compares as Ruby's ==: 2.5 is not the Integer 2, 2.0
# and 2r are, and an exception or a Proc is not there.
def exc
  raise "a"
rescue => x
  x
end
x = exc
pr = proc { 1 }
p [1, 2].count(2.5), [1, 2].include?(2.5), [1, 2].index(2.5), [2, 1, 2].rindex(2.0)
p [2].any?(2.5), [2].all?(2.5), [2].none?(2.5), [2].one?(2.0)
a = [1, 2, 3, 2]
p a.delete(2.5), a, a.delete(2.0), a, a.delete(3r), a, a.delete(Complex(1, 0)), a
p [1, 2].delete(2.5) { |v| [v] }, [1, 2].delete(x) { |v| v.message }
f = [1.5, 2.0]
p f.delete(3r / 2), f, f.include?(2r), f.count(2r), f.index(Complex(2, 0)), f.delete(x), f
p({ "a" => 2 }.value?(2.5), { "a" => 2 }.value?(2.0), { "a" => 2 }.value?(2r), { 1 => 2 }.value?(x), { "a" => "b" }.value?(x))
p [1, 2].count(x), [1, 2].any?(x), [1, 2].all?(x), [1, 2].include?(x), [1, 2].index(x), [1, 2].delete(x)
p ["a"].count(x), ["a"].any?(x), ["a"].delete(x), ["a"].include?(x)
p [1, 2].count(pr), [1, 2].delete(pr), ["a"].count(pr), ["a"].delete(pr), { "a" => 2 }.value?(pr)
g = [1.5, 2.0**70, 2.5]
p g.include?(2**70), g.count(2**70), g.delete(2**70), g
