# `alias_method m, m` with a name the run gives, in a program whose classes
# have instance methods named like the lowering's predicates and its hook
# (an options object answering `method_defined?` from its Hash), and Hash
# keys and send names that spell them: none is a method of a class or
# module itself, so the call still lowers.
class Options < Hash
  def method_defined? = self[:method_defined?]
  def private_method_defined? = self[:"private_method_defined?"]
  def alias_method = self[:alias_method]
  def method_added = self[:method_added]
end
o = Options.new
o[:method_defined?] = :yes
p o.method_defined?, o.alias_method
class Other
  def a = 1
  send(:alias_method, :b, :a)
end
p Other.new.b
class Box
  def size = 1
  def self.keep(m) = alias_method(m, m)
end
p Box.keep([:size, :x][ARGV.size])
p Box.new.size
