# A def in a reopened Kernel does not replace a method that Object
# defines itself: a lookup reads Object's own methods before Kernel's.

class Object; def greet_a; :obj; end; end
module Kernel; def greet_a; :ker; end; end
class KA; end
p KA.greet_a
p KA.new.greet_a
p greet_a
p 1.greet_a

# a top-level def is an Object method too
def greet_b; :top; end
module Kernel; def greet_b; :ker; end; end
p KA.new.send(:greet_b)
p greet_b

# an undef_method in Kernel removes only Kernel's method
class Object; def greet_c; :obj; end; end
module Kernel; def greet_c; :ker; end; undef_method :greet_c; end
p KA.new.greet_c
p KA.greet_c

# a class-side method_missing does not answer: Object's method does
class Object; def greet_d; :obj; end; end
module Kernel; def greet_d; :ker; end; end
class KD; def self.method_missing(n, *a); :mm; end; end
p KD.greet_d
p KD.new.greet_d

# a private method of Object stays private
class Object; private def greet_f; :obj; end; end
module Kernel; def greet_f; :ker; end; end
begin
  p 1.greet_f
rescue NoMethodError => e
  p e.class
end
p greet_f

# Kernel's method answers until Object defines its own
module Kernel; def greet_g; :ker; end; end
p 1.greet_g
class Object; def greet_g; :obj; end; end
p 1.greet_g
module Kernel; def greet_g; :ker2; end; end
p 1.greet_g

# calls from method bodies that run after the Kernel def
class Object; def greet_h(x = 1); [:obj, x]; end; end
class KH; def call_it; greet_h; end; end
module Kernel; def greet_h(x = 2); [:ker, x]; end; end
def run_h; [KH.new.call_it, greet_h(5), nil.greet_h, "s".greet_h]; end
p run_h

# a module function is Kernel's own too: Kernel.m answers with it
class Object; def greet_i; :obj; end; end
module Kernel; module_function; def greet_i; :ker; end; end
p Kernel.greet_i

# a visibility word in Kernel changes Kernel's method only
class Object; def greet_j; :obj; end; end
module Kernel; def greet_j; :ker; end; private :greet_j; end
module Kernel; def greet_k; :ker; end; private :greet_k; end
class Object; def greet_k; :obj; end; end
class Object; def greet_l; :obj; end; end
module Kernel; private; def greet_l; :ker; end; end
p KA.new.greet_j, 1.greet_j, KA.new.greet_k, 1.greet_l

# a visibility word in a block or under a condition of a Kernel body changes Kernel's method only
class Object; def greet_m; :obj; end; end
module Kernel; def greet_m; :ker; end; 1.times { private :greet_m }; end
class Object; def greet_n; :obj; end; end
module Kernel; def greet_n; :ker; end; private :greet_n if true; end
module Kernel; def greet_o; :ker; end; 1.times { private :greet_o }; end
p KA.new.greet_m, 1.greet_n
begin
  p 1.greet_o
rescue NoMethodError => e
  puts e.message
end
