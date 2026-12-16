# define_method with a Proc value in a `K.class_eval do .. end` block (or
# module_eval's) runs the Proc on the method's receiver, as in a class
# body; and a define_method block there that takes keywords or a rest
# defines the method with those parameters.
class P
  def initialize(n) = @n = n
  def n = @n
  def self.maker(k) = lambda { |x| n * k + x }
end
K = Class.new(P) do
  define_method(:a, P.maker(1))
end
P.class_eval do
  define_method(:b, P.maker(2))
end
PR = lambda { |x| n * 4 + x }
P.module_eval do
  define_method(:d, &PR)
  define_method(:r) { |*a| n + a.sum }
  define_method(:kw) { |x, k: 2| n + x * k }
end
class Q < P
  class_eval do
    define_method(:e, P.maker(5))
  end
end
p K.new(5).a(1), P.new(5).b(1), P.new(5).d(1), Q.new(5).e(1)
p P.new(5).r(1, 2, 3), P.new(5).kw(1), P.new(5).kw(1, k: 3)
begin
  P.new(5).b
rescue ArgumentError => e
  p e.message
end
