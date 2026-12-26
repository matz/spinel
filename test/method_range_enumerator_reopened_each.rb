# Enumerators made through a Method of a Range, before the program defines
# Range#each, walk the each in effect when they run, as a written call does.
r = 1..3
p r.method(:each_slice).call(2).to_a, r.method(:map).call { |x| x * 2 }
e = r.method(:each_slice).call(2)
f = r.method(:map).call
g = r.method(:select).call
class Range
  def each
    yield 10
    yield 20
  end
end
p e.to_a, f.to_a, g.to_a
p (4..6).method(:map).call.to_a
