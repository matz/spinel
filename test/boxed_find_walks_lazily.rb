# find / detect on a receiver known at run time only (a parameter also called with
# another kind, a local also written another value): a Range of the program's
# objects stops calling succ at the member it answers, and an endless
# generator stops at the first hit; a Hash, an Enumerator of pairs and an
# Array answer as before. The scan walked the whole Range first.
class N
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ
    print @n, " "
    N.new(@n + 1)
  end
end
def pick(r, k = r.detect { |v| v.n > 2 }) = k.n
pick(true) if ARGV.size > 99
p pick(N.new(0)..N.new(9))
h = { a: 1, b: 2 }
h = 3 if ARGV.size > 99
p h.find { |k, v| v == 2 }
e = [5, 6].each_with_index
e = 1 if ARGV.size > 99
p e.detect { |x, i| i == 1 }
a = [1, 2, 3]
a = nil if ARGV.size > 99
p a.find { |x| x > 1 }
p a.find { |x| x > 5 }
g = Enumerator.new { |y| i = 0; loop { y << (i += 7) } }
g = 2.5 if ARGV.size > 99
p g.find { |v| v > 20 }
