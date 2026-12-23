define_method(:dm1) { |a, b| [a, b] }
define_method(:dm2, &proc { |a, b| [a, b] })
define_method(:dm0) { 1 }
p method(:dm1).arity, method(:dm2).arity, method(:dm0).arity
class K
  define_method(:dm3, &proc { |a, b| [a, b] })
  define_method(:dm4) { |a, b = 1| [a, b] }
  define_method(:dm5) { |a| a }
  define_method(:dm6) { 1 }
  define_method(:dm7) { |a, *r| [a, r] }
  define_method(:dm8, &lambda { |a, b = 2| [a, b] })
  [:e1, :e2].each { |n| define_method(n) { |x, y| [n, x, y] } }
end
k = K.new
p K.instance_method(:dm3).arity, K.instance_method(:dm4).arity, k.method(:dm4).arity
p K.instance_method(:dm5).arity, K.instance_method(:dm6).arity, k.method(:dm7).arity
p k.method(:dm8).arity, k.method(:e1).arity, K.instance_method(:e2).arity
p k.method(:dm3).to_proc.arity, k.method(:dm4).to_proc.arity
ms = [k.method(:dm3), k.method(:dm4), k.method(:dm6)]
p ms.map(&:arity)
p k.dm4(1), k.dm3(1, 2), k.e1(1, 2)
