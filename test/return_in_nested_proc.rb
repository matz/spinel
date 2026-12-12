# A return in a proc nested in a proc (or a block inside one) returns from
# the method both are written in, as a return straight in the outer proc does.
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
