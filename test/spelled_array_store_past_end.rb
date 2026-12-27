# A store past the end of an Array a String spells out (bytes, chars)
# leaves a nil gap that reads of the Array and of its copies see.
class Box
  def initialize(v) = @v = v
  def v = @v
end
def ints_of(pattern)
  a = pattern.bytes
  Box.new(a).v[3] = 1
  b = a.dup
  b.sort! { |x, y| (x || -1) <=> (y || -1) }
  p b
end
ints_of("ab")
def f(s)
  a = s.bytes
  Box.new(a).v[3] = 1
  a.each { |x| p x }
  c = s.chars
  c[3] = "z"
  c.each { |x| p x }
  r = (1..s.size).to_a
  r[4] = 9
  r.each { |x| p x }
end
f("ab")
