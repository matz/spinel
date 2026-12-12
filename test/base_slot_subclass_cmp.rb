# `<=>` on a value typed as a base class with no `<=>` of its own runs the
# one its subclasses define: Object's identity answer stood in for it, so a
# sort block or a minmax_by over such values raised "comparison of Gold with
# Silver failed".
class Coin
  attr_reader :w
  def initialize(w) = @w = w
end

class Gold < Coin
  def <=>(o) = o.w <=> @w
end

class Silver < Coin
  def <=>(o) = o.w <=> @w
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)

arr = [mk(0), mk(1), mk(2), mk(3)]
p arr.sort { |x, y| x <=> y }.map(&:w)
p arr.minmax_by { |x| x }.map(&:w)
p(mk(1) <=> mk(2))

# Object's <=> answers 0 for an object a subclass's == calls equal
class Note
  attr_reader :k
  def initialize(k) = @k = k
end

class Pitch < Note
  def ==(o) = o.is_a?(Note) && o.k == @k
end

#: (Integer) -> Note
def nt(i) = i.even? ? Pitch.new(i) : Note.new(i)

p(nt(2) <=> Note.new(2))
p(nt(1) <=> Note.new(1))
