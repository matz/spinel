# A method of Enumerable a class undefines, called by a name known at run time with a forwarded block: NoMethodError,
# also where the method does not use the block.
class Gone
  include Enumerable
  def each
    yield 2
    yield 1
  end
  undef_method :first, :map, :min, :sum, :include?, :sort_by, :to_a, :inject, :each_slice, :select
end
class Kept
  include Enumerable
  def each
    yield 2
    yield 1
  end
end
def try
  r = yield
  p r.is_a?(Enumerator) ? :enum : r
rescue NoMethodError => e
  puts e.message
end
def s(t, n, *a, &b) = t.public_send(n, *a, &b)
def w(t, n, *a, &b) = t.__send__(n, *a, &b)
def m(t, &b) = t.map(&b)
[[4, 3], Gone.new, Kept.new].each do |t|
  %i[first min sum to_a].each { |n| try { s(t, n) }; try { w(t, n) } }
  try { s(t, :first, 1) }
  try { s(t, :include?, 2) }
  try { s(t, :inject, :+) }
  %i[map sum select sort_by].each { |n| try { s(t, n) { |x| x + 1 } }; try { w(t, n) { |x| x + 1 } } }
  try { s(t, :inject) { |x, y| x * y } }
  try { s(t, :min) { |x, y| y <=> x } }
  try { s(t, :each_slice, 1) { |x| x } if t.is_a?(Gone) }
  try { m(t) { |x| x + 1 } }
  try { m(t) }
end
