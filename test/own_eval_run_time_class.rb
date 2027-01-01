# instance_eval, class_eval and their kin on a receiver only the run gives, where some class answers the name by a method of its own.
class K1
  @iv = 3
  def self.instance_eval = :own
end
class N1; @iv = 4; end
xs = [K1, N1]
xs.each { |c| p c.instance_eval { @iv } }
class K2
  @iv = 3
  def self.instance_eval(*a, &b) = :own
end
class N2; @iv = 4; end
xs = [K2, N2]
xs.each { |c| p c.instance_eval { @iv } }
class K3
  @iv = 3
  def self.class_eval(*a, &b) = :own
end
class N3; @iv = 4; end
xs = [K3, N3]
xs.each { |c| p c.class_eval { @iv } }
class K4
  @iv = 1
  def self.class_eval(*a) = :own
  def self.class_exec(*a) = [:ox, a]
end
class S4 < K4; end
class C4; @iv = 9; end
class D4; @iv = 8; end
module M4; @iv = 7; end
[C4, S4, D4, K4, M4].each { |o| p o.class_eval { @iv } }
[C4, S4].each { |o| p o.class_exec(2) { |k| [@iv, k] } }
def ev(k) = k.class_eval { @iv }
p ev(C4), ev(K4)
def eb(k, &b) = k.class_eval(&b)
p eb(C4) { @iv }, eb(K4) { @iv }
k = [C4, K4][1]
p k.class_eval { @iv }
p [C4, K4].last.class_eval { @iv }, [C4, K4].first.class_eval { @iv }
p((3.class_eval { 1 } rescue $!.message))
x = [3, K4]
x.each { |o| p((o.class_eval { 1 } rescue $!.message)) }
h = { a: C4, b: K4 }
h.each { |n, o| puts "#{n} #{o.class_eval { name }}" }
module Ev5
  def instance_eval(*a) = [:ev, name]
end
class K5; extend Ev5; @iv = 1; end
class C5; @iv = 9; end
class A5; def initialize = @iv = 4; end
[C5, K5, A5.new, "s"].each { |o| p o.instance_eval { @iv } }
[C5, K5].each { |o| p o.instance_eval { [1].map { |x| [x, @iv] } } }
r = [C5, K5].map { |o| o.instance_eval { next 5 if @iv; 6 } }
p r
[C5, K5].each { |o| o.instance_eval { @iv = 2 } }
p C5.instance_variable_get(:@iv), K5.instance_variable_get(:@iv)
class K6
  @iv = 1
  def self.class_eval(*a) = [:own, a.size]
  def self.class_exec(*a, &b) = [:ox, a]
end
module Deep6
  class Q6 < K6; @iv = 3; end
end
class C6; @iv = 9; end
class Late6; @iv = 5; end
def each_class = [C6, Deep6::Q6, K6, Late6].each { |k| yield k }
each_class { |k| p k.class_eval { @iv }, k.class_exec(1, 2) { |a, b| [@iv, a + b] } }
i = 0
[C6, K6].each { |k| p [C6, K6][(i += 1) - 1].class_eval { @iv } }
p i
[C6, K6].each { |k| k.class_eval { @iv = 100 } }
p C6.instance_variable_get(:@iv), K6.instance_variable_get(:@iv)
z = [C6, K6].map { |k| k.class_eval { [1, 2].map { |x| x + @iv.to_i } } }
p z
class K7
  @iv = 1
  def self.class_eval(*a) = :own
end
class C7; @iv = 9; end
p [C7, K7].last.class_eval { @iv }, [C7, K7].first.class_eval { @iv }
