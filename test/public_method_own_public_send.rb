# A public_method capture reaches the method itself, past the receiver's own public_send
class Obj
  def public_send(*) = :override
  def foo(a = 0, b = 2) = [a, b]
  def method_missing(n, *a) = n == :ghost ? [:ghost, a] : super
  def respond_to_missing?(n, p = false) = n == :ghost || super
  private
  def hid = 3
end
class Klass
  def self.public_send(*) = :override
  def self.foo = 1
end

def two(o, n) = o.public_method(n).call(1, 3)
def zero(o, n) = o.public_method(n).call
def lit(o) = o.public_method(:foo).call

o = Obj.new
p two(o, ARGV.empty? ? :foo : :bar)
p lit(o)
p zero(o, ARGV.empty? ? :ghost : :bar)
p zero(Klass, ARGV.empty? ? :foo : :bar)
begin
  p zero(o, ARGV.empty? ? :hid : :bar)
rescue NameError
  puts "NameError"
end
p o.public_send(:foo)
