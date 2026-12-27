# a method of a reopened exception takes the block it is called with
class KeyError
  def two = yield(1, 2)
  def arr = yield([3, 4])
  def need = yield
  def given = block_given?
  def each_w
    yield "a"
    yield "b"
    :done
  end
  def twice(&b) = [yield, b.call]
  def opt(a, b = a + 1, *r, k: b, **kw) = yield(a, b, r, k, kw)
end
e = KeyError.new("x")
p e.two { |a, b| [a, b] }, e.two { |a| a }, e.arr { |a, b| [b, a] }, e.arr { _1 }
begin; e.need; rescue LocalJumpError => x; puts x.message; end
p e.given, e.given {}
acc = []
p e.each_w { |s| acc << s }, acc
p e.each_w { |s| break s * 3 }
p e.each_w { |s| next s }
def ret(e) = e.each_w { |s| return s + "r" }
p ret(e)
p e.twice { 7 }
p e.opt(1) { |*x| x }, e.opt(1, 5, 6, k: 7, z: 8) { |*x| x }
n = 10
p e.need { n += 1 }, n
begin; e.need { raise ArgumentError, "in" }; rescue ArgumentError => x; p x.message; end
begin; raise KeyError, "r"; rescue => r; p r.need { r.message }; end
class Sub < KeyError; end
p Sub.new.need { 4 }
begin; raise Sub, "s"; rescue KeyError => r; p r.two { |a, b| a + b }; end
p [KeyError.new, IOError.new][ARGV.size].need { :boxed }
class StandardError
  def one = yield(1)
end
class TypeError
  def one = super
end
class Sub2 < KeyError
  def one = super
end
p TypeError.new.one { |v| v * 10 }, Sub2.new.one { |v| v * 2 }
# a subclass's super hands its block, or one of its own, to the reopened method
class IndexError
  def pk(a) = yield(a)
  def msg = yield(message)
end
class Own < IndexError
  def pk(a) = super { |x| yield x * 2 }
  def msg = super { |x| yield x }
end
class Own2 < IndexError
  def pk(a) = super(a) { |x| yield x }
  def msg(&b) = super(&b)
end
p Own.new.pk(4) { |x| x + 1 }, Own.new("m").msg { |x| x + "1" }
p Own2.new.pk(4) { |x| x + 1 }, Own2.new("m").msg { |x| x + "1" }
# the result covers what the block, the method and its rescue give
class RangeError
  def res
    yield 1
  rescue => z
    z.message
  end
  def cls
    yield 1
  rescue => z
    [z.class]
  end
end
p RangeError.new.res { |x| x }, RangeError.new.res { raise "in" }
p RangeError.new.cls { |x| x }, RangeError.new.cls { raise "in" }
# the block forwarded by, or written in, another method of the exception
class NameError
  def pk = yield(1)
  def go(&b) = pk(&b)
  def g2 = pk { |x| [x, message] }
end
class Own3 < NameError; def pk = [super]; end
p NameError.new("m").go { |x| x }, NameError.new("m").g2
p Own3.new("k").go { |x| x }, Own3.new("k").g2
begin; raise Own3, "r"; rescue NameError => r; p r.g2; end
# a Method or a Symbol as the block
class IOError
  def str = yield("s")
  def two = yield(1, "b")
  def sum = yield(1, 2)
end
def mq(x) = x + "q"
p IOError.new.str(&method(:mq)), IOError.new.str(&:upcase), IOError.new.sum(&:+)
begin; p IOError.new.two(&:to_s); rescue TypeError; puts "TypeError"; end

# an override that passes its block one value, where the reopening passes two
class EncodingError
  def rendered = yield(10, 2)
  def min = yield(1, 2)
  def max = yield(1)
  def fed = yield(1)
  def total
    n = 10
    fed { |x| n += x }
    n
  end
end
class OwnError < EncodingError
  def rendered = yield(10)
  def min = yield(5)
  def fed = yield("s")
end
begin
  raise OwnError
rescue => oe
  p oe.rendered(&:to_s), oe.min(&:to_s), oe.max(&:to_s)
  oe.fed { |x| p x, x * 2 }
end
begin
  raise EncodingError
rescue => oe
  p oe.min { |a, b| [a, b] }, oe.max(&:to_s), oe.total
  oe.fed { |x| p x, x * 2 }
end
