# A program's own local, parameter or block parameter named __self is an
# ordinary variable: a call on it keeps its visibility. A builtin reopening's
# method still reads its receiver.
def receiver_probe = self
obj = Object.new
p obj.send(:receiver_probe).equal?(obj)
__self = obj
begin
  p __self.receiver_probe.equal?(obj)
rescue NoMethodError => e
  p e.class
end

def local_in_def(x)
  __self = x
  __self.receiver_probe
rescue NoMethodError => e
  e.class
end
p local_in_def(obj)
p "s".send(:local_in_def, 3)

def param_named(__self)
  __self.receiver_probe
rescue NoMethodError => e
  e.class
end
p param_named(obj)

[obj].each { |__self| p((__self.receiver_probe rescue $!.class)) }

class Integer
  def twice = self * 2
  def tri = sec + self.sec
  private def sec = self * 3
end
__self = 4
p((__self.sec rescue $!.class))
def int_param(__self) = (__self.sec rescue $!.class)
p int_param(7)
p [1].map { |__self| (__self.sec rescue $!.class) }
p 2.tri
class String
  def shout = upcase + "!"
end
p 21.twice
p "hi".shout
