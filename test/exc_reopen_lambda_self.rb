# a lambda or proc in a method of a reopened exception class holds the exception as self
class StandardError
  def a = -> { "#{self.class}: #{message}" }.call
  def b = proc { full = [self, message]; full.size }.call
  def c = [1].map { -> { self }.call.class }
  def d = lambda { respond_to?(:message) }.call
  def e = -> { -> { message }.call }.call
  def f = -> { raise self }.call
  def g = define_it { self.message }
  def define_it = yield
  def h
    l = -> { is_a?(IOError) }
    l.call
  end
  def i = -> { a }.call
end
class Exception
  def z = -> { message }.call
end
class KeyError
  def k = -> { key }.call
end
p RuntimeError.new("x").a, IOError.new("y").b, KeyError.new("k").c, ArgumentError.new.d
p TypeError.new("t").e, IOError.new.h, RuntimeError.new("r").i, RuntimeError.new("z").z
p IOError.new("g").g
begin
  RuntimeError.new("boom").f
rescue => e
  p e
end
p KeyError.new("m", receiver: {}, key: :q).k
class MyE < StandardError
  def initialize(n) = (super("my"); @n = n)
  def u = -> { [@n, message, self.class] }.call
  def w = -> { @n += 1 }.call
end
m = MyE.new(3)
p m.u, m.w, m.u, m.a
p RuntimeError.new("ie").instance_eval { message }
