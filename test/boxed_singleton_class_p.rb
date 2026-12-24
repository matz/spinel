# singleton_class? on a class value read out of a mixed Array or a Hash.
def mk = Class.new { def self.x = 1 }
s = [mk.singleton_class, []][0]
p s.singleton_class?

class K; end
module M; end
list = [mk.singleton_class, mk, K, M, K.singleton_class, String, String.singleton_class, M.singleton_class, Comparable]
list.each { |c| p c.singleton_class? }
p list.map(&:singleton_class?)
p list.count { |c| c.singleton_class? }
def y(v) = yield(v)
p y(mk.singleton_class) { |v| v }.singleton_class?
h = { a: K.singleton_class, b: 3 }
puts "yes" if h[:a].singleton_class?
begin; h[:b].singleton_class?; rescue NoMethodError => e; puts e.message; end
p h[:a].send(:singleton_class?)
p h[:a]&.singleton_class?
class Own; def self.singleton_class? = :own; end
class Bare; end
[Own, Bare, Bare.singleton_class, 5].each { |c| p c.singleton_class? rescue p $!.class }
