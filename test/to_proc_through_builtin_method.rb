# The to_proc of a Symbol a local holds, which a Method of an Array's or a
# Hash's own read answered: the Symbols found are those the container holds.
h = { k: :reverse, l: [:upcase, :size] }
a = [:reverse, :upcase]

f = h.method(:[]).call(:k)
p f.to_proc.call("ab")
f2 = h.method(:fetch).call(:k)
p f2.to_proc.call("abc")
f3 = h.method(:fetch).call(:none, :capitalize)
p f3.to_proc.call("abc")
f4 = a.method(:first).call
p f4.to_proc.call("abc")
f5 = a.method(:[]).(1)
p f5.to_proc.call("abc")
f6 = a.public_method(:last).call
p ["ab", "cd"].map(&f6)
f7 = h.method(:dig).call(:l, 1)
p f7.to_proc.call("abc")
f8 = "swapcase".method(:to_sym).call
p f8.to_proc.call("aBc")
f9 = h.method(:values_at).call(:k).first
p f9.to_proc.call("abc")

class Box
  def initialize(v) = @v = v
  def [](k) = @v
end
b = Box.new(:chop)
g = b.method(:[]).call(:k)
p g.to_proc.call("abc")

def nothing(o) = (f = o.method(:[]).call(:zz)) ? f.to_proc.call("ab") : nil
p nothing(h)
