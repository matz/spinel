# A class that lists its ivars in the order they were first assigned keeps
# that order where its objects come only from a subclass, a clone or a dup;
# a class no object of which is made lists nothing and still compiles
class Base
  def initialize(r) = (r ? (@b = 1; @a = 2) : (@a = 3; @b = 4))
  def ivs = instance_variables
end
class Kid < Base
end
class Unmade
  def initialize(r) = (r ? (@y = 1; @x = 2) : (@x = 3))
  def show = [instance_variables, inspect]
end
k = Kid.new(true)
j = Kid.new(false)
p k.ivs, j.ivs, k.instance_variables
p k.clone.instance_variables, j.dup.instance_variables
puts k.inspect.sub(/0x\h+/, "0x"), j.inspect.sub(/0x\h+/, "0x")
p Unmade, Unmade.instance_methods(false).sort
