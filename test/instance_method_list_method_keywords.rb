# Keywords given to a Method of a class's instance method list are one more argument.
class K; def a = 1; protected def b = 2; end
class S < K; def c = 1; end
m = S.method(:instance_methods)
n = S.method(:public_instance_methods)
q = S.method(:protected_instance_methods)
[m, n, q].each do |l|
  begin; l.call(false, flag: true); rescue ArgumentError => e; puts e.message; end
  begin; l.call(1, 2, flag: true); rescue ArgumentError => e; puts e.message; end
end
p m.call(flag: true).include?(:a), m.call(false), m.call(**{}).include?(:a), m.call(false, **{})
p q.call(flag: 1), q.call(false)
