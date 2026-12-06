# spinel: reject-unsupported: Module#undef_method is not supported by AOT compilation
# ... where the program names the method to Kernel#method, which does not
# read the run's undefs.
class Box
  def self.drop(name) = undef_method(name)
  def own = 1
  def other = 2
end
m = Box.new.method(:other)
Box.drop([:own, :other][0])
p m.call
