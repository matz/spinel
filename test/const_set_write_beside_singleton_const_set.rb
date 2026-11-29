# A class's own `def self.const_set` is what `C.const_set(:N, v)` calls, in a
# plain class as anywhere: the program's const_set is one a class value
# reaches, and the lowering to a constant write stays off.
class Registry
  def self.const_set(name, value)
    (@set ||= []) << name
    value + 1
  end
  def self.set = @set
end
p Registry.const_set(:N, 1)
p Registry.set
