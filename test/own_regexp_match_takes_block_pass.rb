# A program's own Regexp#match takes a `&` argument as its block parameter.
class Regexp
  def match(x, &b) = [:rm, x, b ? b.call(3) : nil]
end

b = proc { |x| [x] }
p(/1/.match("a1", &b))

def w(s, re, &b) = re.match(s, &b)
p w("a1", /1/) { |x| [x, x] }

re = /1/
p re.match("a1", &b)
p w("a1", re) { 7 }
p w("a1", re)
