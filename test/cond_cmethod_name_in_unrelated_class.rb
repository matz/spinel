# A lone class method under a condition, whose name another, unrelated
# class also defines on its class side: until the def runs, the call
# raises NoMethodError, and a def its body makes is there only once run.
class A
  def self.mk = 1
  def self.mk2 = A.class_eval { def za = 1 }
end
class P
  if ARGV.empty?
    def self.mk(f) = (P.class_exec { def zz = 2 } if f)
  end
  unless ARGV.any? then
    def self.mk2(flag) = (P.class_exec { def zy = 3 } if flag)
  end
end
P.mk(false)
P.mk2(false)
p (P.new.zz rescue $!.class)
p (P.new.zy rescue $!.class)
P.mk(true)
p (P.new.zz rescue $!.class)
p (P.new.zy rescue $!.class)
P.mk2(true)
p P.new.zy
p A.mk
