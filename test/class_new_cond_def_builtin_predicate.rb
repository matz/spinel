# A Class.new evaluated more than once whose block runs a statement and
# defines a method under a condition that calls a builtin method the
# compiler writes in Ruby (any?, count): each evaluation is a class of its
# own, and the block's statement runs at each.
class Base
end
$log = []
def make = (k = Class.new(Base) { $log << :body; unless ARGV.any? then def w = 2 end }; $log << :value; k)
def make2 = Class.new { $log << :two; def v = 3 if [1, 2].count == 2 }
a = make
b = make
c = make2
d = make2
p a == b, a.new.w + b.new.w, c == d, c.new.v + d.new.v, $log
