# A Class.new block that calls a top-level def ahead of a later def, one
# whose body reads no self, makes a class at each evaluation, and none
# before the method that holds the block runs
class K
end
def mk = Class.new(K) { mk(1) if ARGV.size > 99; def v = 1 }
p K.subclasses.size
a = mk
b = mk
p a == b, a.new.v, K.subclasses.size
def note(x) = puts("note #{x}")
def mk2 = Class.new { note(1); def w = 2 }
c = mk2
d = mk2
p c == d, c.new.w
