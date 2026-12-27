# super with a block, to a method the parent class takes from a module it includes after a call of that name on a boxed
# receiver, is a call of a function the C has
class Pre
  def each_pair; yield 1, 2; 3; end
end
[Pre.new, {a: 1}].each { |m| m.each_pair { |k, v| p [k, v] } }
module Walk
  def each_pair
    yield :mod, 0
    :done
  end
end
class ModBase
  include Walk
end
class ModLow < ModBase
  def each_pair = super { |k, v| yield k, v }
end
class ModBare < ModBase
  def each_pair = super
end
class ModProc < ModBase
  def each_pair(&b) = [super(&b), 1]
end
p ModLow.new.each_pair { |k, v| p [k, v] }
p ModBare.new.each_pair { |k, v| p [v, k] }
p ModProc.new.each_pair { |k, v| p k }
[ModLow.new, ModBare.new].each { |m| p m.each_pair { |k, v| p v } }
