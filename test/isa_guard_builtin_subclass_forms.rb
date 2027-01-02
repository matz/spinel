# The ways a subclass can answer the name: include, prepend, attr_reader, undef, alias, define_method,
# method_missing, Class.new.
def t = (yield rescue $!.class)
module M; def size = :m; end
class Inc < String; include M; end
class Pre < String; prepend M; end
class Att < String; attr_reader :size; end
class Un < String; undef size; end
class Al < String; alias size upcase; end
Dyn = Class.new(String) { def size = :dyn }
class Dm < String; define_method(:size) { :dm }; end
class Mm < String; undef_method :size; def method_missing(n, *a) = [:mm, n]; def respond_to_missing?(*) = true; end
class IncA < Array; include M; def first = :f; end
class UnA < Array; undef size; end
class Ow < String; def initialize(a, b); super(a); @b = b; end; attr_reader :b; def size = [super, @b]; end
def s(x)
  if x.is_a?(String)
    t { x.size }
  elsif x.is_a?(Array)
    t { x.size }
  else
    -1
  end
end
def c(x)
  case x
  when String then t { x.size }
  when Array then [t { x.size }, x.first]
  else -1
  end
end
def w(x)
  raise ArgumentError unless x.is_a?(String)
  [t { x.size }, x.upcase, x + "z", x.length, x[0], x.start_with?("a")]
end
[Inc.new("ab"), Pre.new("ab"), Att.new("ab"), Un.new("ab"), Al.new("ab"), Dyn.new("ab"), Dm.new("ab"), Mm.new("ab"),
 Ow.new("ab", 4), IncA.new([1]), UnA.new([1]), "abc", [1, 2], 3, nil].each do |v|
  p [v.class.to_s, s(v), c(v), (w(v) rescue :no)]
end
def mut(x)
  return x unless x.is_a?(String)
  x << "!"
  x.upcase!
  x
end
q = mut(Ow.new("ab", 1)); p q, q.class, q.b, q.size
p mut(+"pq"), mut(1)
def keep(x) = x.is_a?(String) ? [x.freeze, x.frozen?, x.itself.class, x.to_s.class, x.dup.class] : x
p keep(Ow.new("ab", 1)).map { |e| e.to_s }, keep("ab"), keep(2)
