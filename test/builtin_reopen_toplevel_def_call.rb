# A method of a reopened Integer or Float reaches a top-level def by a
# call with no receiver -- a top-level def is a private method of Object,
# which an Integer inherits -- unless the reopened class answers the name
# itself. bigdecimal/util's `Integer#to_d` (`BigDecimal(self)`) is the shape.
def helper(v) = v + 1
def Twice(v) = v * 2
def shout(v) = "#{v}!"

class Integer
  def bumped = helper(self)
  def twice = Twice(self)
  def loud = shout(self)
  def with_own = abs + helper(1)
end

class Float
  def bumped = helper(self)
  def twice = Twice(self)
end

# the reopen's own method of the name answers first
class Integer
  def shout(v) = "own #{v}"
  def louder = shout(self)
end

p 3.bumped
p 5.twice
p 7.loud
p(-4.with_own)
p 1.5.bumped
p 2.25.twice
p 9.louder
p [1, 2, 3].map(&:bumped)
p (2**20).twice
