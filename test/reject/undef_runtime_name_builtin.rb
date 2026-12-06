# spinel: reject-unsupported: Module#undef_method is not supported by AOT compilation
# ... where a name the program spells is a builtin method of every object.
class Box
  def self.drop(name) = undef_method(name)
  def own = 1
end
Box.drop([:own, :inspect][0])
p Box.new.own
