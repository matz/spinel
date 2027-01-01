# spinel: gc-stress

class Index
  def initialize(value)
    @value = value
  end

  def to_int
    Array.new(30) { |k| "index#{k}" * 3 }
    @value
  end
end

class Pair
  def initialize(name)
    @name = name
  end

  def to_ary
    [@name * 2, @name * 3]
  end

  def inspect
    "#<Pair #{@name}>"
  end
end

def busy(value)
  Array.new(30) { |k| "busy#{k}" * 3 }
  value
end

def words
  ["w" * 3, "v" * 4]
end

# a String just built, into a String Array and into a mixed one
def put(a, s) = a[Index.new(0), Index.new(1)] = "#{s}-#{s}"
def put_range(a, s) = a[busy(1)..busy(1)] = "#{s}+#{s}"
strs = ["a", "b", "c"]
p put(strs, "k"), put_range(strs, "m"), strs
mixed = [1, "b", nil]
p put(mixed, "k"), put_range(mixed, "m"), mixed

# a new Array, and an object's to_ary
def fill(a) = a[Index.new(0), Index.new(1)] = words
def spread(a) = a[Index.new(0), Index.new(1)] = Pair.new("p")
strs = ["a", "b", "c"]
p fill(strs), spread(strs), strs
mixed = [1, "b", nil]
p fill(mixed), spread(mixed), mixed

# the value not read
strs = ["a", "b", "c"]
s = "n"
strs[Index.new(0), Index.new(1)] = "#{s}#{s}"
strs[busy(1)..busy(1)] = "#{s}:#{s}"
strs[Index.new(2), Index.new(1)] = []
strs[Index.new(2), Index.new(0)] = words
p strs
mixed = [1, "b", nil]
mixed[Index.new(0), Index.new(1)] = "#{s}#{s}"
mixed[Index.new(1), Index.new(1)] = Pair.new("q")
mixed[busy(3)..] = Array.new
p mixed

# a source that is read without allocating, and boxed or made a handle there
def put_bounds(a, r) = a[Index.new(1), Index.new(1)] = r
def put_literal(a) = a[Index.new(0), Index.new(1)] = "literal"
def drop(a)
  v = (a[Index.new(0), Index.new(2)] = [])
  v
end
3.times do
  mixed = [1, "a", :b]
  p put_bounds(mixed, (10..20)), mixed
  strs = ["a".dup, "b", "c"]
  p put_literal(strs), strs
  ints = [1, 2, 3]
  p drop(ints), ints
end
