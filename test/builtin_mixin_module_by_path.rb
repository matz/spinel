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

# another module of the same last name, with a method of the builtin's name,
# leaves the bare call the builtin's
module Random::Pick
  def pick_bytes = bytes(2)
end
module Other
end
module Other::Pick
  def bytes(n) = "other"
end
class Random
  include Random::Pick
end
p Random.new.pick_bytes.bytesize

# the same module reopened rooted (`::Random::Both`) is one module: a bare
# call of its method there stays the module's, beside a builtin call
module Random::Both
  def both = [bytes(1).bytesize, own_tag]
end
module ::Random::Both
  def own_tag = "own"
end
class Random
  include Random::Both
end
p Random.new.both

# `Random::Nest` written inside another module is that module's own
# (Outer::Random::Nest): its `bytes` is not the top-level module's method
module Random::Nest
  def nest = bytes(2)
end
module Outer
  module Random
  end
  module Random::Nest
    def bytes(n) = "nested"
  end
end
class Random
  include Random::Nest
end
p Random.new.nest.bytesize
