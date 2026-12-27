# spinel: int64
# A block whose `next` answers a Bignum and whose tail an Integer hands the
# yield either one.
class R
  def initialize(a, k: 1) = (@v = [a, k, block_given? ? yield(a) : :none])
  def y(a) = [a, block_given? ? yield : :none]
end
p R.new(0).y(1) { next 1 << 70 if ARGV.size > 99; 2 }
$big = false
def w = yield
p w { next 1 << 70 if $big; 2 }
$big = true
p w { next 1 << 70 if $big; 2 }
