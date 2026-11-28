# A class or module frozen through a boxed value is frozen: freeze sets the
# one per-class flag that frozen? reads, boxed or typed.

module M; end
class K; end
x = [1, K].last
x.freeze
p x.frozen?
[K, M, 1].each { |v| v.freeze }
p [K.frozen?, M.frozen?]
y = [2, Class.new].last
p y.frozen?
y.freeze
p y.frozen?
z = [3, Comparable].last
p z.frozen?
def fz(v) = v.freeze
p fz(String).frozen?
p String.frozen?
p [Integer, Float].map { |c| c.frozen? }
