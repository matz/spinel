# module_function copies a method that the module gets through include
# (the method of an ancestor), as it copies its own, and raises NameError
# for a name no ancestor has.

def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
module E; def he(s) = s; module_function :he; end
module U; include E; module_function :he; end
t { U.he(1) }
t { U.private_instance_methods(false) }
t { U.instance_methods(false) }
t { U.singleton_methods.sort }
t { E.private_instance_methods(false) }
module V; include E; module_function :he; alias h he; module_function :h; end
t { [V.he(2), V.h(3)] }
module Deep1; def dd = :dd; end
module Deep2; include Deep1; end
module Deep3; include Deep2; module_function :dd; end
t { Deep3.dd }
t { Deep3.private_instance_methods(false) }
t { module Nx; module_function :nope; end }
module Nx2; module_function; def a = 1; def b = 2; end
t { [Nx2.a, Nx2.b, Nx2.private_instance_methods(false).sort] }
class UU; include U; def call = he(5); end
t { UU.new.call }
t { UU.new.he(5) }
module Ex; extend self; def x = 1; end
module Ex2; include E; extend self; module_function :he; end
t { Ex2.he(4) }
module Ex3; def self.fn = 1; end
t { E.he(9) }
module Own; def o = 1; module_function :o; end
t { [Own.o, Own.private_instance_methods(false)] }
module Pub; def p1 = 1; public; module_function :p1; end
t { Pub.p1 }
module Two; def a1 = 1; def a2 = 2; module_function :a1, :a2; end
t { [Two.a1, Two.a2, Two.private_instance_methods(false).sort] }
module Over; include E; def he(s) = s * 2; module_function :he; end
t { Over.he(2) }

module Ks; module_function :puts; end
p :ok
module Ks3; module_function :format; end
p Ks3.respond_to?(:format)
p Ks3.format("%03d", 5)
p Ks3.private_instance_methods(false).include?(:format)
def top_helper = :top
module Ks4; module_function :top_helper; end
p Ks4.top_helper
module Ks5; include Kernel; module_function :puts; end
Ks5.puts "kernel"
module Ks6; module_function :dup; end
p Ks6.private_instance_methods(false)
