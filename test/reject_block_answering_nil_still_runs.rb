# reject on a class that includes Enumerable runs a block whose value is
# always nil, and takes a block that may answer nil or an Integer: `!` of a
# value that is always nil still runs it, and a yield's value is read at the
# site it runs at, not as another site's block answered.
class Pair
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
p Pair.new.reject { |x| puts "block #{x}" }
n = 0
r = Pair.new.reject { |x| n += x; nil }
p r, n
p Pair.new.reject { |x| print "b#{x} " }
m = 0
p Pair.new.reject { |x| m += x if x > 5 }, m
p Pair.new.reject { |x| x > 1 ? x : nil }
def neg = (!yield)
p(neg { true })
p(neg { 3 })
p(neg { nil })
p(neg { "s" })
def side = (puts "side"; nil)
p(!side)
p(not side)
x = !(print "e\n")
p x
