# A visibility word in a class body written inside an expression, an argument,
# a receiver or an element, runs where the expression evaluates it.
class Base
  private
  def a = 7
  def b = 8
  def c(x) = x
  def d = 9
  def e = 10
end
class ArgUnder < Base
end
class RecvUnder < Base
end
class ElemUnder < Base
end
class BeginUnder < Base
end
class OrderUnder < Base
end

u = ArgUnder.new
p u.public_send(:c, (class ArgUnder; public :c if ARGV.empty?; end; 1))
p((class RecvUnder; public :a if ARGV.empty?; end; RecvUnder.new).public_send(:a))
p((class RecvUnder; public :b if ARGV.empty?; end; RecvUnder.new).b)
y = [(class ElemUnder; public :d if ARGV.empty?; end; 1)]
p y, ElemUnder.new.d
v = BeginUnder.new
p v.c(begin; class BeginUnder; public :c if ARGV.empty?; end; 2; end)

# an operand ahead of the body does not see the word, one after it does
o = OrderUnder.new
p [o.respond_to?(:e), (class OrderUnder; public :e if ARGV.empty?; end; o.respond_to?(:e))]
