# --emit-rbs writes an Array element that may be nil as `T?`: a write past
# the end leaves nil in the gap, and the RBS must admit it.
def total(a) = a.compact.sum
def count(a) = a.size
def holed = (b = [1]; b[3] = 2; b)
def plain(a) = a.sum
class Box
  attr_reader :names
  def initialize
    @names = ["a"]
    @names[2] = "c"
  end
end
f = [1.0, 2.0]
f[3] = 4.0
p f, total(f)
s = ["x"]
s[2] = "y"
p count(s)
p holed
p plain([1, 2])
p Box.new.names
# A subclass writes the gap, but the numeric mark lives on the parent.
class Series
  def initialize = @values = [1]
end
class ChildSeries < Series
  attr_reader :values
  def add = @values[2] = 3
end
series = ChildSeries.new
series.add
p series.values
