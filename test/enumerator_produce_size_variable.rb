# Enumerator.produce with a size: held in a variable converts it as CRuby
# does: nil, a callable and Float::INFINITY kept, any other value by to_int,
# a TypeError where it has none.
n = ARGV.size > 99 ? nil : 3
e = Enumerator.produce(1, size: n) { _1 + 1 }
p e.size, e.take(4)
f = 3.5
p Enumerator.produce(size: f) { 0 }.size
inf = Float::INFINITY
p Enumerator.produce(0, size: inf) { _1 }.size
l = -> { 9 }
p Enumerator.produce(0, size: l) { _1 }.size
z = nil
p Enumerator.produce(0, size: z) { _1 }.size
class Four
  def to_int = 4
end
p Enumerator.produce(0, size: Four.new) { _1 }.size
s = "x"
p((Enumerator.produce(0, size: s) { _1 } rescue $!.class))
p Enumerator.produce(0, size: 2) { _1 }.size
