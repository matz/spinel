# The nil an Integer's or a Float's variable holds, as a pattern, asks the == the
# program gives NilClass; the number it holds otherwise is compared as before.
class NilClass
  def ==(o) = o.to_s == "none"
end
def int(a) = a.find { |n| n < 0 }
def float(a) = a.find { |n| n < 0.0 }
class Box
  attr_accessor :n
  def kind(v) = case v; when @n then :hit; else :miss; end
end

p(nil == 1)
i, f = int([1, 2]), float([1.5])
p((case :none; when i then :hit; else :miss; end))
p((case "none"; when f then :hit; else :miss; end))
p((case :other; when i then :hit; else :miss; end))
p((case :none; in ^i then :hit; else :miss; end))
p ["none", "x"].any?(i), ["none", "x"].any?(f), ["x"].any?(i), [:none, {}].any?(i)
p i === :none, f === :none, i === :other
b = Box.new
p b.kind(:none), b.kind(:other)
b.n = 4
p b.kind(:none), b.kind(4)
minus = int([4, -3])
p [-3, 2].any?(minus), [5, 2].any?(minus), ["none"].any?(minus)
