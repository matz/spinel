# `x.===(*list)` on an object that may be nil, whose === is Object's over its own
# ==: the list is not the one argument, whatever its length.
class R
  def initialize(v) = @v = v
  attr_reader :v
  def ==(o) = o.is_a?(R) && v == o.v
end
class W
  def ===(*a) = a.size
end

def pick(a) = a.size > 50 ? [3, nil] : [a, a.size > 1 ? { k: 1 } : nil]
def make(i) = i > 5 ? nil : R.new(i)

def eq(i, l)
  r = make(i)
  list, kw = pick(l)
  p kw if ARGV[0]
  r.send(ARGV[0] || :===, *list)
rescue ArgumentError => e
  e.message
end

def ne(i, l)
  r = make(i)
  list, kw = pick(l)
  p kw if ARGV[0]
  r.send(ARGV[0] || :!=, *list)
rescue ArgumentError => e
  e.message
end

lists = [[R.new(1)], [3], [nil], [], [1, 2], [1] * 9, [1] * 12]
lists.each { |l| p [eq(1, l), eq(9, l)] }
lists.each { |l| p [ne(1, l), ne(9, l)] }
p W.new === 3
