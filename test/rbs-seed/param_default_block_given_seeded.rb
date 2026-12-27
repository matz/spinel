# A default that reads `block_given?`, on a method whose --rbs signature pins
# the parameter to bool, stays at the call site: the Symbol that marks an
# omitted argument would not fit the bool slot.
class PdBgSeed
  def bg(x = block_given?) = x
end
p :first
p PdBgSeed.new.bg
