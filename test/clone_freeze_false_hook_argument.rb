class Doc
  attr_reader :tag
  def initialize = @tag = "o"
  def initialize_clone(o, freeze: nil) = (@tag = "clone(#{freeze.inspect})"; super)
end
d = Doc.new
p d.clone.tag, d.clone(freeze: false).tag
p [Doc, 1][0].new.clone(freeze: false).tag
class AS < Array
  attr_reader :x
  def initialize_dup(o) = (@x = "d"; super)
end
p AS.new([1]).dup.x
