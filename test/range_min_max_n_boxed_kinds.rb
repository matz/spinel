# min(n) and max(n) of every kind of Range read out of a container, or given a
# block argument that may be nil: the open end is refused first, then the count.
class D
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = D.new(n + 1)
  def inspect = "D#{n}"
end
def show(l)
  p [l, yield]
rescue => e
  p [l, e.class, e.message]
end
T = Time.at(0).utc
L = [1..3, ..1, 1.., 3..1, 1...3, "a".."c", .."c", "a".., 1.0..2.0, ..1.0, 1.0.., 1..2.5, ..2.5, D.new(1)..D.new(3), ..D.new(3), D.new(1).., T..T, ..T, T.., nil..nil, [3, 1, 2]]
L.each_with_index do |r, i|
  [2, 0, -1].each do |n|
    show("#{i} min #{n}") { r.min(n) }
    show("#{i} max #{n}") { r.max(n) }
  end
  show("#{i} min cmp") { r.min(2) { |x, y| x <=> y } }
  show("#{i} max cmp") { r.max(2) { |x, y| x <=> y } }
end
L.each_with_index do |r, i|
  next if i == 13
  show("#{i} min") { r.min }
  show("#{i} max") { r.max }
  show("#{i} min blk") { r.min { |x, y| x <=> y } }
  show("#{i} max blk") { r.max { |x, y| x <=> y } }
end
def fmin(r, *a, &b) = r.min(*a, &b)
def fmax(r, *a, &b) = r.max(*a, &b)
L.each_with_index do |r, i|
  show("#{i} f0") { i == 13 ? 0 : fmin(r) }
  show("#{i} f1") { fmin(r, 2) }
  show("#{i} f2") { fmax(r, 2) }
  show("#{i} f3") { fmax(r, -1) }
  show("#{i} f4") { fmax(r, -1) { |x, y| x <=> y } }
  show("#{i} f5") { fmin(r, -1) { |x, y| x <=> y } }
  show("#{i} f6") { fmin(r, 2) { |x, y| x <=> y } }
  show("#{i} f7") { r.min(-1) { |x, y| x <=> y } }
  show("#{i} f8") { r&.max(-1) { |x, y| x <=> y } }
end
show("nil") { fmin(nil, 2) }
show("h") { fmin({ b: 1, a: 2 }, 1) }
show("e") { fmin([3, 1].each, 1) }
