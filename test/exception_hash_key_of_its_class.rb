# A rescued exception is a Hash key, and an element of uniq, Set and the set
# operations, by its own class's hash and eql?; one whose class has neither,
# by identity, whatever its ==.
require "set"
class My < StandardError
  def hash = 7
  def eql?(o) = o.is_a?(My) && message == o.message
end
class Kid < My; end
class OnlyEq < StandardError
  def ==(o) = true
end
class OnlyHash < StandardError
  def hash = 7
end
class Reader < StandardError
  attr_reader :hash
  def initialize(m) = (super; @hash = m.size)
  def eql?(o) = true
end
def get(k, m = "a")
  raise k, m
rescue Exception => x
  x
end
a, b, z = get(My), get(My), get(My, "z")
h = {a => 1}
p h[b], h[z], h.key?(b), {a => 1, b => 2}.size, {get(Kid) => 3}[a], {My.new("a") => 4}[b], {b => 5}[My.new("a")]
p [a, b, z].uniq.size, ([a, z] - [b]).size, ([a, z] & [b]).size, ([a] | [b, z]).size, [a, 1, "x", b].uniq.size
p [a, b, z].tally.values, [a, b, z].group_by { |x| x }.size, [a, b].uniq { |x| x }.size
s = Set.new
s << a << b << z
p s.size, s.include?(get(My)), [a].eql?([b]), {1 => a}.eql?({1 => b}), [a].hash == [b].hash
c, d = get(ArgumentError), get(ArgumentError)
p c == d, [c, d].uniq.size, {c => 1}[d], {c => 1}[c], ([c] - [d]).size, [c].eql?([d]), [c] == [d]
e, f = get(OnlyEq), get(OnlyEq)
p e == f, [e, f].uniq.size, {e => 1}[f]
i, j = get(OnlyHash), get(OnlyHash)
p [i, j].uniq.size, {i => 1}[j], {i => 1}[i]
q, r, t = get(Reader, "ab"), get(Reader, "cd"), get(Reader, "e")
p [q, r, t].uniq.size, {q => 1}[r], {q => 1}[t]
