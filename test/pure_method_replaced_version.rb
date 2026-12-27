# A method that only computes on numbers, with a loop, defined twice in a
# class, in a program that sends a name the run time gives: the first
# definition is reached by nothing and has no C function, and writing
# another such method, whose calls are matched against their names, leaves
# it out.
class Gauge
  attr_accessor :n
  def initialize(n) = @n = n

  def drain
    k = 9
    k -= 1 while k > 0
    k
  end

  def level(k)
    t = 0
    while k > 0
      t += half(k) + @n
      k -= 1
    end
    t
  end

  def half(k)
    s = 0
    while k > 1
      k -= 2
      s += 1
    end
    s
  end

  def drain
    k = 9
    k -= 2 while k > 1
    k
  end
end
g = Gauge.new(3)
p g.level(4)
g.n += 1
p g.level(9), g.half(7)

class Fwd
  def initialize(o) = @o = o
  def go(mid, *a) = @o.__send__(mid, *a)
end
p Fwd.new(g).go(ARGV[0] || :n)
p Fwd.new(g).go(ARGV[0] || :drain)
