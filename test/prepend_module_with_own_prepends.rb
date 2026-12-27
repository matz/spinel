# A class that prepends a module gets the modules that one prepends, in front of it.
module A; def f = [:a] + super; def g = 1; end
module B; def f = [:b] + super; end
module P; prepend A, B; def f = [:p] + super; end
module P1; include P; def f = [:p1] + super; end
class Base; def f = [:base]; end
class C1 < Base; prepend P; def f = [:c1] + super; end
class C2 < Base; prepend P1; def f = [:c2] + super; end
class C4 < Base; prepend P if ARGV.empty?; def f = [:c4] + super; end
class C5 < Base; prepend P if ARGV.size > 0; def f = [:c5] + super; end
class C7 < Base; prepend P; prepend A; def f = [:c7] + super; end
class C8 < Base; prepend P; prepend P; def f = [:c8] + super; end
class C9 < Base; include A; prepend P; def f = [:c9] + super; end
p C1.new.g, C1.new.is_a?(A), C1.include?(A)
class D1 < C1; prepend P; def f = [:d1] + super; end
p D1.new.f
class E1; prepend P; def f = [:e]; class << self; prepend P; def f = [:se]; end; end
p E1.new.f, E1.f
[C1, C4, C5, C7, C8, C9].each { |k| p [k, k.new.f, k.ancestors.take(6)] }
module Q; 1.times { prepend A }; def f = [:q]; end
class F1; prepend Q; end
p F1.new.f
class F2; def f = [:f2]; end
x = F2.new
p x.f
class F2; prepend P; end
p x.f
