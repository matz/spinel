# An alias to new or initialize keeps the block of its own class's new, though
# another class's new uses one too.
class First
  def self.new = yield
end
class Second
  def self.build = yield
  class << self
    alias new build
  end
end
class Third
  attr_reader :v
  def set = @v = yield
  alias initialize set
end
class Fourth
  attr_reader :v
  def fill = @v = yield
  alias_method :initialize, :fill
end
p First.new { 5 }
p Second.new { 7 }
p Third.new { 8 }.v
p Fourth.new { 9 }.v
