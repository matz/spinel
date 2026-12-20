x = 10
define_method(:k1) { |a = {}, b: nil, c: nil| [a, b, c, x] }
p k1(1, c: 2), k1(c: 2), k1
p 5.k1(b: 1)
p Object.public_method_defined?(:k1)
define_method(:k2) { |a, *r, z, &blk| [a, r, z, blk ? blk.call : nil] }
p k2(1, 2), k2(1, 2, 3, 4) { :b }
define_method(:k3) { |**kw| kw }
p k3(a: 1)
define_method(:k4) { |a, b:| [a, b] }
p k4(1, b: 2)
p((k4(1) rescue $!.message))
p((k1(1, d: 2) rescue $!.message))
p method(:k1).arity, method(:k4).parameters, method(:k2).arity
define_method(:k5) { |a, k: (a * 2)| x += 1; [a, k, x] }
p k5(3), k5(3, k: 1), x
private define_method(:k6) { |k: 1| k }
p k6(k: 2)
p((1.k6 rescue $!.class))
define_method("k7") { |n:| return n * 2; 0 }
p k7(n: 4)
