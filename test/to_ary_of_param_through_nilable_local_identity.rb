# to_ary or to_a, as a method's answer, of a typed Array parameter read
# through a local that may also be nil: the Array itself (equal? true).
def wrap(o) = (x = o; x = nil if ARGV.size > 99; x).to_ary
def wrap2(o)
  y = o
  y = nil if ARGV.size > 99
  y.to_a
end
a = ["s"]
p wrap(a).equal?(a)
b = [1]
p wrap(b).equal?(b)
c = [1.5, 2.5]
p wrap2(c).equal?(c), wrap2(c)
p wrap2(a).equal?(a)
