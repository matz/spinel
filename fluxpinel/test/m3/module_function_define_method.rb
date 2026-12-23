# define_method after a bare module_function
module U
  module_function
  define_method(:a) { 1 }
  def b = 2
end
p U.b, U.a, U.private_instance_methods(false).sort, U.singleton_methods.sort
class K; include U; def t = [a, b]; end; p K.new.t, (K.new.a rescue $!.class)
module V; module_function; def z = 1; public; define_method(:y) { 2 }; end
p V.singleton_methods, V.public_instance_methods
class PV; private; define_method(:q) { 1 }; end; p PV.private_instance_methods(false)
