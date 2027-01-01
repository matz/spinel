# spinel: share
# Only dup loses the singleton ==, even when the clone is unfrozen.
# The mixed arrays exercise the boxed copy hook.
class Word < String; end
class List < Array; end
class Table < Hash; end
class Span < Range; end
class Stamp < Time; end

w = Word.new("a")
def w.==(other) = false
w.freeze
b = [w, 1].first
p [w.dup == "a", w == "a", w.clone == "a", w.clone(freeze: true) == "a", w.clone(freeze: false) == "a"]
p [b.dup == "a", b == "a", b.clone == "a", b.clone(freeze: true) == "a", b.clone(freeze: false) == "a"]

a = List.new([1])
def a.==(other) = false
a.freeze
b = [a, 1].first
p [a.dup == [1], a == [1], a.clone == [1], a.clone(freeze: true) == [1], a.clone(freeze: false) == [1]]
p [b.dup == [1], b == [1], b.clone == [1], b.clone(freeze: true) == [1], b.clone(freeze: false) == [1]]

h = Table.new
def h.==(other) = false
h.freeze
b = [h, 1].first
p [h.dup == {}, h == {}, h.clone == {}, h.clone(freeze: true) == {}, h.clone(freeze: false) == {}]
p [b.dup == {}, b == {}, b.clone == {}, b.clone(freeze: true) == {}, b.clone(freeze: false) == {}]

r = Span.new(1, 2)
def r.==(other) = false
r.freeze
b = [r, 1].first
p [r.dup == (1..2), r == (1..2), r.clone == (1..2), r.clone(freeze: true) == (1..2), r.clone(freeze: false) == (1..2)]
p [b.dup == (1..2), b == (1..2), b.clone == (1..2), b.clone(freeze: true) == (1..2), b.clone(freeze: false) == (1..2)]

t = Stamp.new(2000)
def t.==(other) = false
t.freeze
b = [t, 1].first
p [t.dup == Time.new(2000), t == Time.new(2000), t.clone == Time.new(2000), t.clone(freeze: true) == Time.new(2000), t.clone(freeze: false) == Time.new(2000)]
p [b.dup == Time.new(2000), b == Time.new(2000), b.clone == Time.new(2000), b.clone(freeze: true) == Time.new(2000), b.clone(freeze: false) == Time.new(2000)]

# A super into BasicObject#!= asks the == on this particular copy.
class K < String
  def !=(other) = super
end
x = K.new("a")
def x.==(other) = nil
def x.size(n = 1) = 42
p [x.dup != "a", x != "a", x.clone != "a"]
p [x.size, x.dup.size, x.clone.size]
