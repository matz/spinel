# spinel: reject-unsupported: unsupported call
# A method_added hook a module defines, extended into the class: an alias
# runs it, so `alias_method m, m` with a name the run gives stays refused
# (the module's instance methods are the class's own once extended).
module Hook
  def method_added(m) = puts("added #{m}")
end
class Box
  extend Hook
  def self.keep(m) = alias_method(m, m)
  def size = 1
end
Box.keep(:size)
p Box.new.size
