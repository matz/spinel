# A `#:` comment that does not parse as RBS is a warning, and the comment
# is ignored: a signature that parses still counts.
class Greeter
  #: () -> top ! NameError
  def greet = "hi"

  #: (Integer -> String
  def twice(n) = "hi" * n

  attr_reader :name #: String)

  #: (Integer) -> Integer
  def add(n) = n + 1

  def initialize = @name = "g"
end

g = Greeter.new
puts g.greet, g.twice(2), g.name, g.add(1)
