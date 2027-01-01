# spinel: share
# An ordinary singleton method over a builtin, with no comparison.
# The mixed arrays exercise the boxed copy hook.
class Word < String
  def label = :class
end
class List < Array; end
class Table < Hash; end
class Span < Range; end
class Stamp < Time; end

w = Word.new("a")
def w.size = 99
def w.label = :singleton
def w.extra = :extra
w.freeze
b = [w, 1].first
p [w.dup.size, w.size, w.clone.size, w.clone(freeze: true).size, w.clone(freeze: false).size]
p [b.dup.size, b.size, b.clone.size, b.clone(freeze: true).size, b.clone(freeze: false).size]
p [w.dup.clone.label, w.clone.dup.label, b.dup.label, b.clone(freeze: false).label]
p [(w.dup.extra rescue :missing), w.clone.extra, (b.dup.extra rescue :missing), b.clone(freeze: false).extra]
p [w.dup.respond_to?(:extra), w.clone.respond_to?(:extra), b.dup.respond_to?(:extra), b.clone(freeze: false).respond_to?(:extra)]

a = List.new([1])
def a.size = 99
a.freeze
b = [a, 1].first
p [a.dup.size, a.size, a.clone.size, a.clone(freeze: true).size, a.clone(freeze: false).size]
p [b.dup.size, b.size, b.clone.size, b.clone(freeze: true).size, b.clone(freeze: false).size]

h = Table.new
def h.size = 99
h.freeze
b = [h, 1].first
p [h.dup.size, h.size, h.clone.size, h.clone(freeze: true).size, h.clone(freeze: false).size]
p [b.dup.size, b.size, b.clone.size, b.clone(freeze: true).size, b.clone(freeze: false).size]

r = Span.new(1, 2)
def r.size = 99
r.freeze
b = [r, 1].first
p [r.dup.size, r.size, r.clone.size, r.clone(freeze: true).size, r.clone(freeze: false).size]
p [b.dup.size, b.size, b.clone.size, b.clone(freeze: true).size, b.clone(freeze: false).size]

t = Stamp.new(2000)
def t.year = 99
t.freeze
b = [t, 1].first
p [t.dup.year, t.year, t.clone.year, t.clone(freeze: true).year, t.clone(freeze: false).year]
p [b.dup.year, b.year, b.clone.year, b.clone(freeze: true).year, b.clone(freeze: false).year]
