# A conversion method whose parameters are all optional is called with
# none, so the runtime's conversion bridges reach it as they reach one
# that takes no parameters.

class ToInt
  def to_int(x = 3) = x + 1
end
p Integer(ToInt.new)

class ToI
  def to_i(x = 5, y = 2) = x * y
end
p Integer(ToI.new)

class ToF
  def to_f(x = 1.5) = x * 2
end
p Float(ToF.new)

class ToStr
  def to_str(sep = "-") = "a#{sep}b"
end
p "x" + ToStr.new

class Both
  def to_int(n = 7) = n
end
objs = [Both.new, ToInt.new]
objs.each { |o| p Integer(o) }
p [10, 20, 30, 40, 50, 60, 70, 80][Both.new]

# boxed, so the runtime's conversion reaches each through the bridge
boxed = [ToInt.new, ToI.new, ToF.new, Both.new, 1]
p Integer(boxed[0])
p Integer(boxed[1])
p Float(boxed[2])
p Array.new(boxed[3], 0).size
p [1, 2, 3, 4, 5, 6, 7, 8].fetch(boxed[3])
