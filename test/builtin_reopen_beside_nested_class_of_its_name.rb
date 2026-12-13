# A `class Symbol` in a module's body defines a class of that module's
# (ActionDispatch::Journey::Nodes::Symbol, in a large application program),
# not a reopening of the builtin Symbol: its defs are none of Symbol's, so a
# bare call in a real reopening of Symbol (`name`) is still the builtin's,
# and a bare call in the nested class is its own method's.
class Symbol
  def to_param
    name
  end
end

module Nodes
  class Terminal
    def initialize(left) = @left = left
    def left = @left
  end

  class Symbol < Terminal
    def name = "node:#{left}"
    def type = :SYMBOL
    def describe = "#{type} #{name} #{length}"
    def length = 3
  end
end

p :abc.to_param
p Nodes::Symbol.new(:x).name
p Nodes::Symbol.new(:x).describe
p :abcd.length

# A reopening written `Object::Symbol` is the builtin's too.
class Object::Symbol
  def to_label = "#{name}!"
end
p :abc.to_label
