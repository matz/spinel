# Which module or class a class variable belongs to beside extend: extend
# adds none of the module's variables to the class.
module I0; @@a = 4; def self.g = @@a; def m = @@a; end
class C; extend I0; @@a = 5; def self.own = @@a; end
p I0.g, C.own, C.m, C.class_variables, C.class_variable_get(:@@a)
module I1; @@d = 1; def r = @@d; end
class F; include I1; def w = @@d = 7; end
F.new.w
p F.new.r, F.class_variables
module X1; @@e = 1; def cm = @@e; def set(v) = @@e = v; end
class G; @@e = 2; extend X1; def self.mine = @@e; end
G.set(3)
p G.cm, G.mine
