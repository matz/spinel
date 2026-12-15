# A block pass to a filter a Hash has too, in a method called with an
# Integer Array at one site and with Hashes typed late (a block's
# parameter) at another: the Hash's block takes the key and the value.
def ki(o, &b) = o.keep_if(&b)
def sb(o, &b) = o.select!(&b)
def fb(o, &b) = o.filter!(&b)
def rb(o, &b) = o.reject!(&b)
def di(o, &b) = o.delete_if(&b)
def sl(o, &b) = o.select(&b)
def fl(o, &b) = o.filter(&b)
def rj(o, &b) = o.reject(&b)

ev = proc { |x| x.even? }
p ki([1, 2, 3, 4], &ev), sb([1, 2, 3, 4], &ev), fb([1, 2, 3, 4], &ev), rb([1, 2, 3, 4], &ev)
p di([1, 2, 3, 4], &ev), sl([1, 2, 3, 4], &ev), fl([1, 2, 3, 4], &ev), rj([1, 2, 3, 4], &ev)
p sb([2, 4], &ev), rb([1, 3], &ev)

[{ a: 1, b: 2, c: 3 }].each do |h|
  seen = []
  p ki(h.dup) { |k, v| seen << [k, v]; v.odd? }
  p seen
  p sb(h.dup) { |k, v| v > 1 }, fb(h.dup) { |k, v| k == :a }
  p rb(h.dup) { |k, v| v == 2 }, di(h.dup) { |k, v| v < 3 }
  p sl(h) { |k, v| v.odd? }, fl(h) { |k, v| k != :c }, rj(h) { |k, v| v.odd? }
  p sb(h.dup) { |k, v| v > 0 }, rb(h.dup) { |k, v| v > 5 }
  p h
end

# the same through an instance variable
class Box
  def initialize(o) = @o = o
  def ki(&b) = @o.keep_if(&b)
  def rj(&b) = @o.reject(&b)
end
p Box.new([1, 2, 3]).ki(&:odd?), Box.new([1, 2, 3]).rj(&:odd?)
[{ a: 1, b: 2 }].each { |h| p Box.new(h.dup).ki { |k, v| v.odd? }, Box.new(h).rj { |k, v| v.odd? } }
