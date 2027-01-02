# A block's local keeps what it was given when the method that runs the block
# rescues a raise of it, also where the rescue is in a lambda or proc of the
# method that runs the block; a lambda that rescues beside the yield is no
# matter to it.

def beside(a)
  size = lambda do
    a.size
  rescue NoMethodError
    nil
  end
  yield 1
  size.call
end

def in_lambda(n)
  l = lambda do |x|
    yield x
  rescue ArgumentError => e
    e.message
  end
  l.call(n)
end

def in_proc(n)
  l = proc { |x| begin; yield x; rescue ArgumentError => e; e.message; end }
  l.call(n)
end

def in_arrow(n)
  l = ->(x) { (yield x) rescue "modifier" }
  l.(n)
end

def named(n, &blk)
  l = lambda do |x|
    blk.call(x)
  rescue ArgumentError => e
    e.message
  end
  l.call(n)
end

def handed(n, &blk)
  l = lambda do |x|
    in_lambda(x, &blk)
  rescue TypeError => e
    e.message
  end
  l.call(n)
end

def anonymous(n, &)
  l = lambda do |x|
    plain(x, &)
  rescue ArgumentError => e
    e.message
  end
  l.call(n)
end

def plain(n) = yield(n)

def both(n)
  size = lambda do
    n.length
  rescue NoMethodError
    -1
  end
  begin
    yield n
  rescue ArgumentError
    size.call
  end
end

class Base
  def run(n) = yield(n)
end
class Sub < Base
  def run(n)
    l = lambda do |x|
      super(x) { |y| yield y }
    rescue ArgumentError => e
      e.message
    end
    l.call(n)
  end
end

def count(kind)
  sum = 0
  part = 0.0
  r = nil
  3.times do |i|
    step = lambda { |x| x + i }
    r = case kind
        when :beside then beside([1, 2]) { |x| sum += step.(x); part += 0.5 }
        when :in_lambda then in_lambda(i) { |x| sum += step.(x); part += 0.5; raise ArgumentError, "a#{x}" if x > 0 }
        when :in_proc then in_proc(i) { |x| sum += step.(x); part += 0.5; raise ArgumentError, "a#{x}" if x > 0 }
        when :in_arrow then in_arrow(i) { |x| sum += step.(x); part += 0.5; raise ArgumentError, "a#{x}" if x > 0 }
        when :named then named(i) { |x| sum += step.(x); part += 0.5; raise ArgumentError, "a#{x}" if x > 0 }
        when :handed then handed(i) { |x| sum += step.(x); part += 0.5; raise TypeError, "t#{x}" if x > 0 }
        when :anonymous then anonymous(i) { |x| sum += step.(x); part += 0.5; raise ArgumentError, "a#{x}" if x > 0 }
        when :both then both(i) { |x| sum += step.(x); part += 0.5; raise ArgumentError, "a#{x}" if x > 0 }
        when :super then Sub.new.run(i) { |x| sum += step.(x); part += 0.5; raise ArgumentError, "a#{x}" if x > 0 }
        end
  end
  [kind, sum, part, r]
end

%i[beside in_lambda in_proc in_arrow named handed anonymous both super].each { |k| p count(k) }

# the same with plain locals, which no proc of the block holds
def sums_in_lambda(n)
  s = 0
  f = 0.0
  in_lambda(n) { |x| s += x; f = x * 1.5; raise ArgumentError, "no" }
  [s, f]
end
def sums_in_arrow(n)
  s = 0
  in_arrow(n) { |x| s += x; s *= 2; raise ArgumentError, "no" }
  s
end
def sums_in_proc(n)
  s = 0
  in_proc(n) { |x| s += x; s *= 3; raise ArgumentError, "no" }
  s
end
def sums_both(n)
  s = 0
  both(n) { |x| s += x; s *= 5; raise ArgumentError, "no" }
  s
end
p sums_in_lambda(4), sums_in_arrow(4), sums_in_proc(4), sums_both(4)

# the rescue is in a method the one called hands its block on to
def rescued
  yield 1
  yield 2
rescue ArgumentError
  9
end
def through
  l = lambda { Integer("x") rescue 0 }
  rescued { |x| yield x }
  l.call
end
def through_plain = rescued { |x| yield x }
def through_anonymous(&) = rescued(&)
def through_named(&b) = rescued(&b)
def through_rest(...) = rescued(...)
def through_two = [0].each { |_| through_plain { |x| yield x + 1 } }
def through_catch = catch(:out) { yield 1; yield 2 }
def through_ensure
  yield 1
  yield 2
ensure
  $ran = true
end
def chained
  a = b = c = d = e = f = g = 0
  h = 0.5
  through { |x| a += x; raise ArgumentError if x == 2 }
  through_plain { |x| b += x; h *= 3; raise ArgumentError if x == 2 }
  through_anonymous { |x| c += x; raise ArgumentError if x == 2 }
  through_named { |x| d += x; raise ArgumentError if x == 2 }
  through_rest { |x| e += x; raise ArgumentError if x == 2 }
  through_two { |x| f += x; raise ArgumentError if x == 3 }
  through_catch { |x| g += x; throw :out if x == 2 }
  [a, b, c, d, e, f, g, h]
end
p chained
def ensured
  s = 0
  begin
    through_ensure { |x| s += x; raise "no" if x == 2 }
  rescue RuntimeError
  end
  s
end
p ensured

class Parent
  def run(n)
    yield n
  rescue ArgumentError
    7
  end
end
class Child < Parent
  def run(n)
    s = 0
    super(n) { |x| s += x; raise ArgumentError }
    s
  end
end
class Passing < Parent
  def run(n)
    l = lambda { Integer("x") rescue 0 }
    super(n) { |x| yield x }
    l.call
  end
end
p Child.new.run(4)
def passing
  s = 0
  Passing.new.run(6) { |x| s += x; raise ArgumentError }
  s
end
p passing

# an each that rescues, under the methods Enumerable builds on it
class Rescued
  include Enumerable
  def each
    yield 1
    yield 2
  rescue ArgumentError
    nil
  end
end
def over_each
  a = b = c = d = 0
  Rescued.new.each_with_index { |x, i| a += x + i; raise ArgumentError if i == 1 }
  Rescued.new.map { |x| b += x; raise ArgumentError if x == 2 }
  Rescued.new.select { |x| c += x; raise ArgumentError if x == 2 }
  Rescued.new.each_with_object([]) { |x, _| d += x; raise ArgumentError if x == 2 }
  [a, b, c, d]
end
p over_each

# the loop each_with_index runs
def totals(a)
  out = [0.0, 0.0]
  out.each_with_index do |_, j|
    s = 0.0
    a.each { |x| s += x * (j + 1) }
    out[j] = s
  end
  out
end
p totals([1.5, 2.5])
p [3, 4].each_with_index.size
