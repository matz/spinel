require_relative "bigsmall"
class Counter
  attr_reader :count
  def take(n)
    sum = 0
    n.times { |i| sum += i }
    [n.to_i, sum, n.succ]
  end
end
[true, false].each { |how| [0, 3, -4].each { |n| p BigSmall.types(how, n) } }
x = BigSmall.make(3)
p x, x.to_i, x + 1, x.succ, x.even?, x.to_s(2), x.digits, x.pred, x.gcd(6), x[0]
x.times { |i| p i }
x.upto(4) { |i| p i }
p [10, 20, 30, 40][x], "ab" * x, x <=> 3, x == 3
counter = Counter.new
p BigSmall.send_to(3, counter), BigSmall.receive(3)
p BigSmall.yield(3) { |n| n.times.to_a }
BigSmall.set_ivar(3, counter)
p counter.count, counter.count.succ
counter.count.times { |i| p i }
BigSmall.array(3).each { |n| p n.to_i, n.times.to_a }
p BigSmall.array(3).sum, BigSmall.hash(3)[:count].succ
BigSmall.keep(3)
GC.start
p BigSmall.kept_type
# rb_int2big's value keeps to the Bignum operators
p BigSmall.converted(2**40) * 2**40, BigSmall.converted(2**62) + 2**62, BigSmall.converted(1) << 100, BigSmall.converted(10)**30
