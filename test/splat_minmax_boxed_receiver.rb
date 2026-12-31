# t.minmax(*args) where t may be an Array or an object that includes Enumerable.
class Walk
  include Enumerable
  def each
    yield 4
    yield 5
    yield 3
    self
  end
end

class SubWalk < Walk
end

def ends(t, *a) = t.minmax(*a)
def ends_by(t, *a, &b) = t.minmax(*a, &b)
def ends_of(t, a) = t.minmax(*a)

[[4, 5, 3], Walk.new, SubWalk.new, 1..4, { b: 1, a: 2 }].each do |t|
  p ends(t)
  p ends_of(t, [])
end
[[4, 5, 3], Walk.new].each do |t|
  p ends_by(t)
  p ends_by(t) { |x, y| y <=> x }
end
[[4, 5, 3], Walk.new].each do |t|
  p ends(t, 1)
rescue ArgumentError => e
  puts e.message
end
