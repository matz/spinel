# A class's const_get and const_defined? find a top-level constant however
# the program assigns it.
class K; end
class L < K; end
module M
  Object::DEEP = :deep
  ::ROOT = :root
  INNER = 1
end
E1 = 4
Object::PORT = 123
A, B = 1, 2
D ||= 3
::R2 = "r2"
Object::OW ||= [1]
class Holder; end
Holder::OWN = :own

p K.const_defined?(:E1), K.const_defined?(:PORT), K.const_defined?(:A), K.const_defined?(:B), K.const_defined?(:D)
p K.const_defined?(:DEEP), K.const_defined?(:ROOT), K.const_defined?(:R2), K.const_defined?(:OW)
p K.const_defined?(:OWN), K.const_defined?(:INNER), K.const_defined?(:NOPE)
p K.const_defined?(:PORT, false), K.const_defined?(:A, false)
p K.const_get(:PORT), K.const_get(:A), K.const_get(:B), K.const_get(:D)
p K.const_get(:DEEP), K.const_get(:ROOT), K.const_get(:R2), K.const_get(:OW)
%w[E1 PORT A B D DEEP ROOT R2 OW OWN INNER NOPE].each do |n|
  p L.const_get(n)
rescue NameError => e
  puts e.message
end
p M.const_get(:PORT), Holder.const_get(:OWN)
p Object.const_get(:PORT), Object.const_defined?(:A)
begin
  K.const_get(:PORT, false)
rescue NameError => e
  puts e.message
end
p defined?(::PORT), defined?(::A), defined?(::DEEP)
