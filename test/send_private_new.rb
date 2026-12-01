# `send(:new, ...)` reaches a private_class_method :new, as matrix's
# `self.class.send(:new, ...)` does; public_send is held to it
class M
  private_class_method :new
  def self.make(x) = new(x)
  def initialize(x) = @x = x
  def x = @x
  def dup2 = self.class.send(:new, @x + 1)
end
class Sub < M
end
m = M.make(1)
p m.dup2.x
s = Sub.make(5)
p s.dup2.class
begin
  M.public_send(:new, 1)
rescue NoMethodError => e
  puts e.message
end
