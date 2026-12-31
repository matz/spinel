# `self.class.new` where a reader is named `class`: the class it answers is built.
class Part
  attr_reader :v
  def initialize = @v = 7
end

class Read
  attr_reader :class
  def initialize(k) = @class = k
  def another = self.class.new
end

class ReadBelow < Read; end

[Read.new(Part), ReadBelow.new(Part)].each { |r| p r.another.v }
