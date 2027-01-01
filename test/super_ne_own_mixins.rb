# spinel: share
# A `super` from `!=` reaches the `!=` of a module on the class's own chain:
# at any depth, through a builtin module too, and one mixed in under a
# condition where that ran.
module Hits
  def !=(o) = :hit
end
module Misses
  def !=(o) = :miss
end
module N1
  include Hits
end
module N2
  include N1
end
module N3
  include N2
end
module N4
  include N3
end
module N5
  include N4
end
module N6
  include N5
end
module N7
  include N6
end
module N8
  include N7
end
module N9
  include N8
end
class Far
  include N9
  def ==(o) = true
  def !=(o) = super
end
class FarWord < String
  include N9
  def !=(o) = [super]
end
p Far.new != 1, FarWord.new("a") != "a"

module Enumerable
  include Hits
end
class List
  include Enumerable
  def each = yield(1)
  def !=(o) = [super]
end
p List.new != 1

module Maybe
  include Hits if ARGV.empty?
  prepend Misses unless ARGV.empty?
end
class Through
  include Maybe
  def !=(o) = [super]
end
class Front
  prepend Hits if ARGV.empty?
  def !=(o) = super
end
class Neither
  include Misses unless ARGV.empty?
  prepend Misses unless ARGV.empty?
  def !=(o) = [super]
end
p Through.new != 1, Front.new != 1, Neither.new != 1
