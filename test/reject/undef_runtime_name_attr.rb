# spinel: reject-unsupported: Module#undef_method is not supported by AOT compilation
# ... where a name the program spells is an attr_reader's.
class Box
  attr_reader :size
  def self.drop(name) = undef_method(name)
  def own = 1
end
Box.drop([:own, :size][1])
p Box.new.own
