# A #to_int or #to_str defined at the top level, or in a reopened
# Object, is every object's: an implicit conversion of a program object, of
# main or of Object.new calls it, as CRuby's does.
def to_int = 1
class Object
  def to_str = "obj<#{self.class}>"
end
class Bar; end
class Own
  def to_int = 2
  def to_str = "own"
end

b = Bar.new
p "abc"[b], [10, 20, 30][b], [1, 2, 3].first(b), "ab" * b, [1, 2].rotate(b)
p (+"abc").insert(b, "x"), Array.new(b, :z)
p Integer(b)
x = [Bar.new, 1].first
p [10, 20, 30][x]
p [10, 20, 30][Own.new]
p "abcd"[self], [10, 20, 30][Object.new]
s = +"ab"
p s.setbyte(self, 98), s

p "x" + b
p "x" + Own.new
p "obj<Bar>".casecmp?(b), "obj<Bar>" == b
p "a-obj<Bar>-b".split(b)


[true, :a, "s", []].each { |v| p [10, 20, 30][v] }
p [10, 20, 30][nil] rescue p $!
