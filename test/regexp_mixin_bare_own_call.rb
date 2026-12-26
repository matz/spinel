# A bare call, in a module mixed into Regexp or MatchData, of a name the
# module and the class both have is the class's own.
module Named
  def source = :mine
  def names = :mine
  def match(s) = :mine
  def via = [source, names, match("a")[0]]
  def klass = self.class
end
class Regexp
  include Named
end
class MatchData
  include Named
  def pair = [names, self.names]
end
p(/a/.via)
p "a".match(/(?<x>a)/).pair

module Kind
  def class = :kind
end
class Regexp
  include Kind
  def own = [self.class, self&.class]
  def called = self.class.name
end
p(/a/.own, /a/.called)
