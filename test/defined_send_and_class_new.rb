# defined? of a send asks for the send itself, whatever name it carries, and of
# Class.new for new; neither is a constant or the call of the name.
x = "abc"
v = [1, nil][ARGV.size]
u = [1, nil][ARGV.size + 1]
class K; end
module M; def self.f = 1; end
p defined?(Class.new), defined?(K.new), defined?(Module.new), defined?(Struct.new(:a)), defined?(String.new)
p defined?(Nope.new), defined?(K.nope), defined?(M.f), defined?(Class.new(K)), defined?(Object.new)
p defined?(x.public_send(:foo)), defined?(x.send(:size)), defined?(x.__send__(:foo)), defined?(1.public_send(:zork)), defined?(send(:zork))
p defined?(v&.size), defined?(v&.zork), defined?(u&.size), defined?(x&.size), defined?(x&.zork), defined?(nil&.foo)
p defined?(x.size.zork), defined?(x.size.succ), defined?(x.public_send(:size).succ)
p defined?(Class), defined?(Class.name), defined?(Class.nope), defined?(Comparable.instance_methods)
class Bare < BasicObject; def self.mk = new; end
bare = Bare.new
p defined?(bare.__send__(:foo)), defined?(bare.public_send(:foo)), defined?(x.send(nope)), defined?((x.send(:size)))
C2 = Class.new(K) { def z = 1 }
p defined?(C2.new.send(:z).zork), defined?(C2.new.send(:z).succ), C2.new.send(:z), Class.new(K).superclass
