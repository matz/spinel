# spinel: reject-unsupported: Module#undef_method is not supported by AOT compilation
# ... where the program has a method_missing, which would answer the call
# the undef takes away.
class Box
  def self.drop(name) = undef_method(name)
  def own = 1
  def method_missing(name, *args) = 0
end
Box.drop([:own][0])
p Box.new.own
