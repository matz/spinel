# An include of a module Kernel already includes changes nothing: the module is among the ancestors, behind Kernel, so
# Kernel's own functions answer ahead of the module's methods of their names.
module N
  def format(*a) = "n"
  def sprintf(*a) = "ns"
  def zed(*a) = [:zed, *a]
end
module Kernel
  include N
end

p format("%d", 1)

class A
  include N
  def go = format("%d", 2)
  def other = zed(3)
end
p A.new.go, A.new.other
p A.include?(N), A.new.is_a?(N)
begin
  A.new.format(1)
rescue NoMethodError => e
  puts e.message
end

class B
end
class C < B
  include N
  def go = [format("%d", 4), sprintf("%03d", 5)]
end
p C.new.go

class Object
  include N
end
p format("%d", 6), zed(7), 5.zed(8)
p method(:format).owner
m = method(:format)
p m.call("%d", 9)

def top = format("%x", 255)
p top
