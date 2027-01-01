# json's Loader builds the classes its options name (`dc.new(v)`), set and
# time have such calls too, and nothing here reaches those methods: what they
# would hand an initialize is no evidence for the program's own. The calls of
# parse below reach time's, not json's.
require "json"
require "set"
require "time"
class Base
  def initialize(n) = @n = n
end
class Forest < Base
  def advance(x) = (x * 31 + @n) & 1048575
end
class Learner < Base
  def advance(x) = (x * 17 + @n) & 1048575
end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
x = 1
1000.times { x = h.model.advance(x) }
p x
p Time.parse("2020-01-02 03:04:05 UTC").min
