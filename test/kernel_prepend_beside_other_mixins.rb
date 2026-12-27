# A method of a module prepended to Kernel runs whatever other classes and modules mix in under other names of their own.
module N; def puts(*a) = super("n", *a); end
module Kernel; prepend N; end
puts "x"
module A; def g = [:a]; end
module P; prepend A; def g = [:p]; end
module Q; prepend P; def g = [:q]; end
class I; include Q; end
p I.new.g
module M; def h = [:m]; end
class J; prepend M; include P; def h = [:j]; end
p J.new.h, J.new.g
