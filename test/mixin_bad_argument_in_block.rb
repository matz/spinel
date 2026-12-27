# A mixin of what is no module, in the block of a call that does not run, by
# send, and in value position.
module M; end
class K; end
CC = 3
x = 1
def never = Class.new { send(:include, 3) }
def never_module = Module.new { __send__(:extend, CC) }
Class.new { prepend 3 } if x > 5
if x > 5
  Class.new(K) { send(:prepend, "a") }
end
[].each { Module.new { send(:include, M, CC) } }
l = -> { Class.new { def a = 1; class << self; include K; end } }
p l.class

y = (x > 5 ? (K.class_eval { include M, CC }) : 2)
p y
x > 5 && (M.module_eval { prepend CC, M })
begin
  x < 5 && (K.class_eval { include M, CC })
rescue TypeError => e
  puts e.message
end
p K.include?(M)
begin
  y = (x < 5 ? (K.class_eval { prepend 3 }) : 2)
rescue TypeError => e
  puts e.message
end
p y

begin
  class A; send(:include, 3); end
rescue TypeError => e
  puts e.message
end
