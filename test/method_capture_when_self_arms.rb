# A `when` arm holding a Method calls it with the case subject: every method
# the Method may hold takes the subject's type, a subclass's override the
# capture's self switch reaches included, also where the Method comes out
# of a method that makes it, and through to_proc.

def ok?(x) = x == 1

class A
  def m = method(:ok?)
  def check(v) = case v when method(:ok?) then :yes else :no end
  def via(v) = method(:ok?).to_proc.call(v)
end
class B < A; def ok?(x) = x.start_with?("h"); end
class C < A; def ok?(x) = x > 2.5; end

p C.new.check(3.5), B.new.check("hi"), A.new.check(1), A.new.check(2)
p C.new.via(3.5), B.new.via("ho"), A.new.via(1)

mb = B.new.m
mc = C.new.m
r = case "hi" when mb then :yes else :no end
s = case 3.5 when mc then :yes else :no end
t = case 1 when A.new.m then :yes else :no end
p r, s, t

def classify(v, mb, mc)
  case v
  when mb then :b
  when mc then :c
  else :none
  end
end
p classify(3.0, mc, mc), classify(1.0, mc, mc)
p [case 4.5 when mc then 1 else 0 end, case 0.5 when mc then 1 else 0 end]
