# A module written under a path (`module Random::Fmt`), included by that
# path into a builtin, reaches the builtin's methods with a bare call, as
# the same module written inside the builtin's body does.
module Random::Fmt
  def three = bytes(3)
  def pick(n) = random_number(n)
end
class Random
  include Random::Fmt
end
r = Random.new(5)
p r.three.bytesize
p (0...4).cover?(r.pick(4))

module String::Shout
  def shout = upcase + "!"
end
class String
  include String::Shout
end
p "hi".shout

# rooted on both sides
module ::Random::Twice
  def twice = bytes(2) * 2
end
class Random
  include ::Random::Twice
end
p Random.new.twice.bytesize
