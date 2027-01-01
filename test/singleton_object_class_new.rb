# The class of an object that has methods of its own is the one it was made
# of, never its singleton class: `new` on it builds that class.
class Tree
  attr_reader :size
  def initialize(size) = @size = size
end

oak = Tree.new(1)
def oak.name = "oak"
p oak.class.new(2).size

class Pine < Tree
  def initialize(size) = super(size * 10)
end
pine = Pine.new(1)
def pine.kind = self.class
p pine.kind.new(3).size

elm = Tree.new(4)
class << elm
  def kind = self.class
end
kinds = [elm.kind, pine.kind]
p kinds.map { |k| k.new(5).size }
p kinds.map(&:name), oak.name
