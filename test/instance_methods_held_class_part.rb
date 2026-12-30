# spinel: defer-refusals
# A class held in a value whose own methods its one body does not make in one go: the list is CRuby's, or the call
# raises NotImplementedError, and never a list the class had not (yet, or any more)
$k = nil
def ask = $k ? $k.instance_methods(false).sort : []
def told?(want)
  ask == want
rescue NotImplementedError
  true
end
p told?([])

class Halfway
  def one = 1
  $k = self
  p told?([:one])
  def two = 2
end
p told?([:one, :two])

class Base
  def self.inherited(k)
    $k = k
    p told?([])
  end
end
class Heir < Base
  def one = 1
end
p told?([:one])

begin
  class Broken
    def one = 1
    private :nope
    def two = 2
  end
rescue NameError
  $k = Broken
end
p told?([:one])

class Reopened
  def one = 1
  def two = 2
end
$k = Reopened
p told?([:one, :two])
class Reopened
  private :two
end
p told?([:one])

class Grown
  def one = 1
end
$k = Grown
p told?([:one])
Grown.class_eval { def three = 3 }
p told?([:one, :three])

class Undone
  def one = 1
  undef one
  def two = 2
  alias three two
end
$k = Undone
p told?([:three, :two])

module Extra
  def extra = 1
end
class OwnInclude
  def self.include(m)
    $k = self
    p told?([:one])
  end
  def one = 1
  include Extra
  def two = 2
end
p told?([:one, :two])

class OwnPrivate
  def self.private(*)
    $k = self
    p told?([:one])
  end
  def one = 1
  private :one
  def two = 2
end
p told?([:one, :two])

# a builtin is there before the program reopens it
$k = [Comparable, StandardError, 3][ARGV.size + 1]
def added?(want)
  $k.instance_methods(false).include?(:added_later) == want
rescue NotImplementedError
  true
end
p added?(false)
class StandardError
  def added_later = 1
end
p added?(true)
