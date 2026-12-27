# try_convert on a class in a variable: one arm for the classes below each builtin, none for a class with its own.
class T < String; end
class T2 < T; end
class L < Array; end
class H < Hash; end
class Own < String; def self.try_convert(x) = [:own, x]; end
class OwnB < Own; end
class Pl; end
class PlO; def self.try_convert(x) = :plo; end
def q(k, x) = k.try_convert(x)
[T, T2, L, H, Own, OwnB, String, Array, Hash, PlO].each { |k| p q(k, "a"), q(k, [1]), q(k, {a: 1}), q(k, 1) }
begin; q(Pl, 1); rescue NoMethodError => e; puts e.message; end
begin; q(3, 1); rescue NoMethodError => e; puts e.message; end
begin; q(nil, 1); rescue NoMethodError => e; puts e.message; end
begin; q("s", 1); rescue NoMethodError => e; puts e.message; end
def r(k) = k.try_convert("z")
p r(T), r(L), r(Own)
z = [T, 1][ARGV.size]
p z.try_convert("a"), z.try_convert([1])
y = [H, L, 2][ARGV.size]
p y.try_convert({a: 1}), y.try_convert([1])
x = ARGV.empty? ? L : "s"
p x.try_convert([4])
class Q; attr_accessor :k; def initialize(k) = @k = k; def go(v) = @k.try_convert(v); end
p Q.new(T).go("b"), Q.new(H).go("b"), Q.new(String).go("c")
class M < String; def self.<=(o) = raise("mine"); end
p [M, T].map { |k| k.try_convert("m") }
