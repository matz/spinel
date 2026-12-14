# A return in a proc nested in a proc (or a block inside one) returns from
# the method both are written in, as a return straight in the outer proc does;
# in a lambda, from the lambda (m6 on).
def m1; pa = proc { pb = proc { return 31 }; pb.call; 32 }; pa.call; 33; end
p m1
def m2; pa = proc { [1, 2].each { |x| pb = proc { return x * 10 if x > 1 }; pb.call }; 7 }; pa.call; 8; end
p m2
def m3; pa = proc { pb = proc { return "s" }; pb.call; :no }; pa.call; :done; end
p m3
# a lambda's return stays the lambda's
def m4; pa = proc { l = -> { return 41 }; l.call + 1 }; pa.call; end
p m4
# a block given to a program's own define_method, which yields it, is a
# proc's: its return leaves the method too
class Reg
  def self.define_method(*) = yield
end
def m5(c); pr = proc { Reg.define_method(:q) { return :left if c }; :proc_end }; [pr.call, :method_end]; end
p m5(true), m5(false)
# In a lambda, a return in a proc it creates (or in a proc or block inside
# one) returns from the lambda, with the value the return gives
def m6; l = lambda { pb = proc { return 61 }; pb.call; 62 }; [l.call, 63]; end
p m6
def m7(c); l = -> { pa = proc { pb = proc { return "s" if c }; pb.call; :pa }; pa.call; 72 }; [l.call, 73]; end
p m7(true), m7(false)
# a proc that leaves its lambda by `next` has no home to return to
l8 = lambda { |x| pb = proc { return x * 2 }; next pb if x == 0; pb.call; 0 }
p l8.call(4)
pr = l8.call(0)
begin; pr.call; rescue LocalJumpError => e; p e.class; end
l9 = lambda { pb = proc { return 91 }; pb.call; 92 }
p l9.call
puts "after the top-level lambda"
# a break out of a method's or a lambda's proc-return home unlinks it as a
# return does
def m10(&b); $m10 = proc { return 1 }; b.call; 0; end
p m10 { break 102 }
begin; $m10.call; rescue LocalJumpError => e; p e.class; end
def l10(&b) = lambda { $l10 = proc { return 1 }; b.call; 0 }.call
p l10 { break 101 }
begin; $l10.call; rescue LocalJumpError => e; p e.class; end
# a return out of a rescue body gives back the caller's rescue depth
def m11; pr = proc { return 11 }; begin; raise "x"; rescue; pr.call; end; end
l11 = -> { pr = proc { return 12 }; begin; raise "x"; rescue; pr.call; end }
r = nil
1100.times { r = [m11, l11.call] }
p r, $!
