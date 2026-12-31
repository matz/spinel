# spinel: share
# As comparable_eq_reentry_method.rb, where what asks == in the <=> is the
# initialize of an object it builds, which no text there names: of a class it
# names or holds, an exception it raises, a record or a copy with another member.
class Value
  attr_reader :n
  def initialize(n) = @n = n
end

def all(a, b) = [a == b, a != b, a === b]

$pair = []
class Asked
  attr_reader :same
  def initialize = @same = $pair[0] == $pair[1]
end

class Unasked
  attr_reader :same
  def initialize = @same = false
end
KINDS = [Asked, Unasked]

class Naming < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    Asked.new.same ? 0 : @n <=> o.n
  end
end

class Holding < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    KINDS[0].new.same ? 0 : @n <=> o.n
  end
end

class Refused < StandardError
  def initialize(msg = "refused")
    @same = $pair[0] == $pair[1]
    super
  end
end

class Raising < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    raise Refused
  rescue Refused
    @n <=> o.n
  end
end

# the same where the class of the exception is a value
class Late < StandardError
  def initialize(msg = "late")
    @same = $pair[0] == $pair[1]
    super
  end
end
ERRORS = [Late, ArgumentError]

class Failing < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    raise ERRORS[0], "again"
  rescue StandardError
    @n <=> o.n
  end
end

Pair = Struct.new(:a) do
  def initialize(a)
    super
    $pair[0] == $pair[1]
  end
end
RECORDS = [Pair, 1]

class Recording < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    RECORDS[0][@n].a <=> o.n
  end
end

Mark = Data.define(:at) do
  def initialize(at:)
    $pair[0] == $pair[1] if at > 0
    super
  end
end
MARK = Mark.new(at: 0)
MARKS = [MARK, 1]

class Marking < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    MARK.with(at: @n).at <=> o.n
  end
end

class Remarking < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    MARKS[0].with(at: @n).at <=> o.n
  end
end

[Naming, Holding, Raising, Failing, Recording, Marking, Remarking].each do |k|
  a = k.new(2)
  b = [k.new(1), k.new(2)]
  p [k, all(a, b[1]), all(a, b[0]), all(a, a), a == b[1], b.include?(a)]
end
p Raising.new(1) <=> Raising.new(2), Marking.new(3) > Marking.new(2)
p [Failing.new(2), Failing.new(1)].min.n
