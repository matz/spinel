# spinel: share
# Each hook can write ivars before clone applies the final freeze.
# A boxed clone(freeze: false) still runs initialize_clone with false.
module CopyLog
  attr_reader :via
  def initialize_dup(other)
    super
    @via = :dup
  end
  def initialize_clone(other, freeze: nil)
    super
    @via = [:clone, freeze]
  end
end
class Word < String
  include CopyLog
end
class List < Array
  include CopyLog
end
class Table < Hash
  include CopyLog
end
class Span < Range
  include CopyLog
end
class Stamp < Time
  include CopyLog
end

def report(copies)
  p copies.map { |x| [x.via, x.frozen?] }
end

w = Word.new("a")
def w.size = 99
# Only a clone runs a hook defined on the object itself.
def w.initialize_dup(other)
  super
  @via = :singleton_dup
end
def w.initialize_clone(other, freeze: nil)
  super
  @via = [:singleton_clone, freeze]
end
w.freeze
b = [w, 1].first
report([w.dup, w.clone, w.clone(freeze: true), w.clone(freeze: false)])
report([b.dup, b.clone, b.clone(freeze: true), b.clone(freeze: false)])
p [w.dup.size, w.clone.size, b.dup.size, b.clone(freeze: false).size]

a = List.new([1])
def a.size = 99
a.freeze
b = [a, 1].first
report([a.dup, a.clone, a.clone(freeze: true), a.clone(freeze: false)])
report([b.dup, b.clone, b.clone(freeze: true), b.clone(freeze: false)])
p [a.dup.size, a.clone.size, b.dup.size, b.clone(freeze: false).size]

h = Table.new
def h.size = 99
h.freeze
b = [h, 1].first
report([h.dup, h.clone, h.clone(freeze: true), h.clone(freeze: false)])
report([b.dup, b.clone, b.clone(freeze: true), b.clone(freeze: false)])
p [h.dup.size, h.clone.size, b.dup.size, b.clone(freeze: false).size]

r = Span.new(1, 2)
def r.size = 99
r.freeze
b = [r, 1].first
report([r.dup, r.clone, r.clone(freeze: true), r.clone(freeze: false)])
report([b.dup, b.clone, b.clone(freeze: true), b.clone(freeze: false)])
p [r.dup.size, r.clone.size, b.dup.size, b.clone(freeze: false).size]

t = Stamp.new(2000)
def t.year = 99
t.freeze
b = [t, 1].first
report([t.dup, t.clone, t.clone(freeze: true), t.clone(freeze: false)])
report([b.dup, b.clone, b.clone(freeze: true), b.clone(freeze: false)])
p [t.dup.year, t.clone.year, b.dup.year, b.clone(freeze: false).year]
