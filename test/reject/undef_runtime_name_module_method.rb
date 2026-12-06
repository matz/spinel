# spinel: reject-unsupported: Module#undef_method is not supported by AOT compilation
# An undef_method by a name the run gives, where a name the program spells
# is a method of a module the class includes: the module's method is no
# guarded one, so the undef is refused where it is compiled, not where it runs.
module Tools
  def tool = 5
end
class Box
  include Tools
  def self.drop(name) = undef_method(name)
  def own = 1
end
Box.drop([:tool, :own][0])
p Box.new.own
