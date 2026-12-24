# clone(freeze: v) on a boxed builtin value beside a class which defines clone
class C; def clone = :c; end
p C.new.clone
def t
  yield
rescue ArgumentError => e
  e.message
end
vals = [true, false, nil, 1]
vals.each do |v|
  [Time.at(2).utc, "ab", [1], 7].each do |x|
    p t { r = x.clone(freeze: v); [r, r.frozen?] }
  end
end

# an object of a class with its own clone runs that clone
class K
  def clone(freeze: nil) = [:k, freeze]
end
class Sub < K; end
class Plain; end
v = ARGV.empty?
[K.new, Sub.new, C.new, Plain.new, "s"].each do |x|
  p t { r = x.clone(freeze: v); r.is_a?(Array) || r.is_a?(Symbol) ? r : [r.class, r.frozen?] }
  p t { r = x.clone(freeze: true); r.is_a?(Array) || r.is_a?(Symbol) ? r : [r.class, r.frozen?] }
end
p [K.new, 1][ARGV.size].clone(freeze: v)

# a literal freeze: leaves a clone which calls super to the runtime's copy
class Sup
  def clone(freeze: nil) = super
end
class Fwd
  def clone(...) = super
end
p [Sup.new, 1][ARGV.size].clone(freeze: true).frozen?
p [Sup.new, 1][ARGV.size].clone(freeze: false).frozen?
p [Sup.new.freeze, 1][ARGV.size].clone(freeze: nil).frozen?
p [Fwd.new.freeze, 1][ARGV.size].clone(freeze: nil).frozen?
p [Fwd.new, 1][ARGV.size].clone(freeze: true).frozen?
