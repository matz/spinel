# `x.exception(m)` on a boxed x builds an exception of x's class where x is an exception class. What it is handed is no
# argument of any other class's constructor.
class Single
  def initialize(n = 5) = @n = n
  def run = @n + 1
end
class Own < StandardError
  attr_reader :a
  def initialize(a, b = 2)
    @a = a
    super("own #{a} #{b}")
  end
end
class Sub < Own; end
Anon = Class.new(ArgumentError) { def initialize(x) = super("anon #{x}") }
class KeyError
  def tag = "reopened"
end
class Maker
  def self.exception(m = 1) = "maker #{m}"
end
class Plain
  def exception(m = 1) = "plain #{m}"
end
Pair = Struct.new(:a, :b)

def show(x)
  puts "#{x.class}: #{x.respond_to?(:message) ? x.message : x}"
end

def one(e, m)
  show e.exception(m)
rescue NoMethodError => err
  puts "NoMethodError: #{err.message}"
end

def any(e, *r)
  show e.exception(*r)
rescue NoMethodError, ArgumentError => err
  puts "#{err.class}: #{err.message}"
end

[ArgumentError.new("a"), ArgumentError, Own, Sub, Anon, KeyError, Maker, Plain.new, Single, 3, Pair, Plain, Exception,
 IOError].each do |k|
  one(k, "m")
  any(k)
  any(k, "z")
end
one(Own, [1, 2])
one(Anon, :s)
one(Own.new(1), nil)
p [KeyError, 1][0].exception("k").tag
p [Own, 1][0].exception("q").a

k = [Single, 2][0]
p k.new.run, k.new(7).run
pair = [Pair, 2][0]
p pair.new(1, "b")
