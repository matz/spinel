# A send in a block of a Kernel function's name (putc, print, sleep) that
# an Object reopening defines before the block is made reaches the
# reopening's method, on a plain Object, a program object or a builtin's
# value alike: the block runs after the def, however late it runs. IO's own
# putc still answers for an IO. So does an alias or alias_method of the
# name in a reopening.
def t = yield
class Foo; end
class Object
  def putc(*x) = [:pc, x]
  def print(*x) = [:pr, x]
  def sleep(*x) = [:sl, x]
end
p t { Object.new.send(:putc, 65) }
p t { Object.new.send(:print, 66) }
p t { Object.new.public_send(:sleep, 1) }
o = Object.new
p t { o.send(:putc, 67) }
pr = proc { |v| v.send(:print, 68) }
p pr.call(Foo.new)
p pr.call(nil)
r = nil
[1].each { r = 1.send(:sleep, 2) }
p r
[Object.new, Foo.new, 3, "s"].each { |v| p v.send(:putc, 69) }
p t { $stdout.send(:putc, 70) }
class Object
  def zz(*x) = [:zz, x]
  alias rand zz
  alias_method :srand, :zz
end
p Object.new.send(:rand, 1)
p t { Object.new.send(:rand, 2) }
p t { Object.new.send(:srand, 3) }
