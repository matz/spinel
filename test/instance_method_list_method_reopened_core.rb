# A Method of instance_methods counts its arguments whatever the program makes of Hash#empty? and Array#size.
class Hash; def empty? = true; end
class K; def a = 1; end
m = K.method(:instance_methods)
begin; p m.call(false, flag: true); rescue ArgumentError => e; puts e.message; end
p m.call(flag: true).include?(:a)
class Array; def size = 0; def push(*) = self; def empty? = true; end
begin; p m.call(false, flag: true); rescue ArgumentError => e; Kernel.puts e.message; end
begin; p m.call(false, 2); rescue ArgumentError => e; Kernel.puts e.message; end
