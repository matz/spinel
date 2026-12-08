# The implicit-conversion hooks a reopened builtin class may define where
# the conversions call them (or, as in CRuby, have no need to): these pairs
# answer as CRuby's do, and stay allowed. The other pairs are refused at
# the conversion (test/reject/conversion_hook_*).
class String
  def to_ary = [self, 2]
  def to_str = "H"
  def to_proc = proc { |x| [:s, x] }
end
p(["", "ab"].map { |x, y| y })
p("x" + "s")
p [1].map(&"q")

class Integer
  def to_proc = proc { |x| x * 10 }
end
p [1, 2].map(&3)

class Float
  def to_proc = proc { |x| x + 0.5 }
end
p [1].map(&1.5)

class Hash
  def to_hash = {h: 1}
  def to_a = [:never]
end
def g(**kw) = kw
p g(**{k: 1})
h = {a: 1}
p [*h]

class Array
  def to_a = [:never]
  def to_ary = [:never]
  def to_proc = proc { |x| [:arr, x] }
end
p [*[7, 8]]
a, b = [3, 4]
p [a, b]
p [1].map(&[9])

class NilClass
  def to_a = [:nil_a]
  def to_hash = {n: 1}
end
p [*nil]
p g(**nil)
