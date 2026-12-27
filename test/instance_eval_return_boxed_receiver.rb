# a block that instance_eval or instance_exec runs on a receiver held boxed and
# that returns from its method answers the method's own kind
class B
  def get = 42
  def name = "b"
end
class D
  def get = 7
end
def grab(b)
  b.instance_eval { b = [b].map { |v| v }[0]; return get }
end
p grab(B.new)
def one(b)
  c = [b, 1][0]
  c.instance_eval { return get }
end
p one(B.new)
p one(D.new)
def str(b)
  c = [b, 1][0]
  c.instance_exec(2) { |n| return name * n }
end
p str(B.new)
def flt(b)
  c = [b, 1][0]
  c.instance_eval { return get * 1.5 }
end
p flt(B.new)
def cond(b, f)
  c = [b, 1][0]
  if f
    c.instance_eval { return get }
  else
    -1
  end
end
p cond(B.new, true), cond(B.new, false)
def held(b)
  c = [b, 1][0]
  x = c.instance_eval { return get }
  x
end
p held(B.new)
def arr(b)
  c = [b, 1][0]
  c.instance_eval { return [get] }
end
p arr(B.new)
def obj(b)
  c = [b, 1][0]
  c.instance_eval { return self }
end
p obj(B.new).class
def arg(b)
  c = [b, 1][0]
  p(c.instance_eval { return get })
end
arg(B.new)
def non(b)
  c = [b, 1][0]
  c.instance_eval { return }
end
p non(B.new)
def beg(b)
  c = [b, 1][0]
  begin
    c.instance_eval { return get }
  rescue NameError
    "no"
  end
end
p beg(B.new), beg(5)
class V
  def initialize(x) = @x = x
  attr_reader :x
end
def val(b)
  c = [b, 1][0]
  c.instance_eval { return V.new(get) }
end
p val(B.new).x
