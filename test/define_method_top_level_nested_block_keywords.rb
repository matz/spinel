$on = [1].first == 1
if $on
  define_method(:a1) { |x, k: 1| [x, k] }
end
unless !$on
  define_method(:a2) { |k:| k }
end
begin
  define_method(:b1) { |k: 2, j:| [k, j] }
rescue
end
[1].each { define_method(:c1) { |k: 3, **rest| [k, rest] } }
1.times do
  define_method("c2") { |*a, k: 4| [a, k] }
end
r = define_method(:d1) { |k: 5| k }
q = (define_method(:d2) { |k: 6| k })
if $on
  private define_method(:e1) { |k: 7| k }
end
p r, q
p a1(0), a1(0, k: 9), a2(k: 8), b1(j: 1), b1(k: 0, j: 1)
p c1, c1(k: 1, z: 2), c2(1, 2), c2(k: 0)
p d1, d1(k: 1), d2(k: 2)
p e1(k: 3)
p Object.public_method_defined?(:c1), Object.public_method_defined?(:d1)
p Object.new.c1(k: 2), Object.new.d1(k: 3)
p method(:c1).parameters, method(:d1).arity
p((a2 rescue [$!.class, $!.message]))
p((b1(j: 1, z: 1) rescue [$!.class, $!.message]))
