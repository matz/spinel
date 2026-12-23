# instance_exec / instance_eval whose block ends in return: the call ends
# the method, which answers the returned value (the C built the receiver
# as the method's value where it answers another kind).
class B
  def get = 42
  def name = "b"
end
def grab(b) = b.instance_exec { return 7 }
p grab(B.new)
def grab2(b)
  b.instance_eval { return get }
end
p grab2(B.new)
def grab3(b)
  b.instance_exec(1) { |x| return name * x }
end
p grab3(B.new)
def grab4(b, flag)
  b.instance_exec { return 5 if flag; get }
end
p grab4(B.new, true), grab4(B.new, false)
def grab5(b)
  b.instance_exec { return b }
end
p grab5(B.new).get
def grab6(b, k)
  return "s" if k
  b.instance_exec { return 1.5 }
end
p grab6(B.new, false), grab6(B.new, true)
x = B.new.instance_exec { 3 }
p x
