# spinel: share
# Non-super self != other must honor singleton and subclass != overrides,
# and rest-arg / 0-arg optional overrides keep CRuby's ArgumentError / fallback.
class Word < String
  def check(other) = self != other
end
class SubWord < Word
  def !=(other) = :sub_ne
end
class List < Array
  def check(other) = self != other
end
class SubList < List
  def !=(other) = :sub_ne
end
class Table < Hash
  def check(other) = self != other
end
class SubTable < Table
  def !=(other) = :sub_ne
end
class Span < Range
  def check(other) = self != other
end
class SubSpan < Span
  def !=(other) = :sub_ne
end
class Stamp < Time
  def check(other) = self != other
end
class SubStamp < Stamp
  def !=(other) = :sub_ne
end

w = Word.new("a")
def w.==(other) = false
def w.!=(other) = :sg_ne
def w.size(*a) = 42
sw = SubWord.new("a")
p [w.check("a"), w.dup.check("a"), w != "a", w.dup != "a", sw.check("a")]
p [w.size, w.dup.size, (w.dup.send(:size, 1) rescue $!.class), (w.dup.public_send(:size, 1) rescue $!.class), (w.dup.method(:size).call(1) rescue $!.class), w.send(:size, 1)]

a = List.new([1])
def a.==(other) = false
def a.!=(other) = :sg_ne
def a.size(*a) = 42
sa = SubList.new([1])
p [a.check([1]), a.dup.check([1]), a != [1], a.dup != [1], sa.check([1])]
p [a.size, a.dup.size, (a.dup.send(:size, 1) rescue $!.class), (a.dup.public_send(:size, 1) rescue $!.class), (a.dup.method(:size).call(1) rescue $!.class), a.send(:size, 1)]

h = Table.new
def h.==(other) = false
def h.!=(other) = :sg_ne
def h.size(*a) = 42
sh = SubTable.new
p [h.check({}), h.dup.check({}), h != {}, h.dup != {}, sh.check({})]
p [h.size, h.dup.size, (h.dup.send(:size, 1) rescue $!.class), (h.dup.public_send(:size, 1) rescue $!.class), (h.dup.method(:size).call(1) rescue $!.class), h.send(:size, 1)]

r = Span.new(1, 2)
def r.==(other) = false
def r.!=(other) = :sg_ne
def r.size(*a) = 42
sr = SubSpan.new(1, 2)
p [r.check(1..2), r.dup.check(1..2), r != (1..2), r.dup != (1..2), sr.check(1..2)]
p [r.size, r.dup.size, (r.dup.send(:size, 1) rescue $!.class), (r.dup.public_send(:size, 1) rescue $!.class), (r.dup.method(:size).call(1) rescue $!.class), r.send(:size, 1)]

t = Stamp.new(2000)
ref = Time.new(2000)
def t.==(other) = false
def t.!=(other) = :sg_ne
def t.year(*a) = 42
st = SubStamp.new(2000)
p [t.check(ref), t.dup.check(ref), t != ref, t.dup != ref, st.check(ref)]
p [t.year, t.dup.year, (t.dup.send(:year, 1) rescue $!.class), (t.dup.public_send(:year, 1) rescue $!.class), (t.dup.method(:year).call(1) rescue $!.class), t.send(:year, 1)]
