# the singleton class of an anonymous class or module, made before a constant names it
a = Class.new { def self.x = 1 }
s = a.singleton_class
B = a
p s, B.singleton_class, s.singleton_class
c = Class.new { def self.singleton_method_added(n) = nil; def self.y = 2 }
C = c
p C.singleton_class, C.y
m = Module.new
m.singleton_class
module X; end
X::Y = m
p m.singleton_class
