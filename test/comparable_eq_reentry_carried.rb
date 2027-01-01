# spinel: share
# As comparable_eq_reentry_method.rb, where a value carries the code that asks
# == in the <=>: a held proc or Method, called or given as a block, or a Hash.
class Value
  attr_reader :n
  def initialize(n) = @n = n
end

def all(a, b) = [a == b, a != b, a === b]

$pair = []
def asks = $pair[0] == $pair[1]
RULE = proc { asks }
RULES = [RULE, 1]
METHOD = method(:asks)
CURRY = ->(a, b) { a == b }.curry
TABLE = Hash.new { |h, k| asks ? 1 : 0 }
TABLES = [TABLE, 1]

class Called < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    RULE.call
    @n <=> o.n
  end
end

class Picked < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    RULES[0].call
    @n <=> o.n
  end
end

class Bound < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    METHOD.call
    @n <=> o.n
  end
end

class Curried < Value
  include Comparable
  def <=>(o) = CURRY[self][o] ? 0 : @n <=> o.n
end

class Applied < Value
  include Comparable
  def <=>(o) = CURRY.(self, o) ? 0 : @n <=> o.n
end

class Given < Value
  include Comparable
  def twice
    yield
    yield
  end
  def <=>(o)
    $pair = [self, o]
    twice(&RULE)
    @n <=> o.n
  end
end

class Fetching < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    TABLE[@n]
    @n <=> o.n
  end
end

class Choosing < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    TABLES[0][@n]
    @n <=> o.n
  end
end

class Listing < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    TABLE.values_at(@n)
    @n <=> o.n
  end
end

class Defaulting < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    TABLE.default(@n)
    @n <=> o.n
  end
end

class Presuming < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    TABLES[0].default(@n)
    @n <=> o.n
  end
end

class Digging < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    [TABLE].dig(0, @n)
    @n <=> o.n
  end
end

class Adding < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    TABLE[@n] += 1
    TABLE.delete(@n)
    @n <=> o.n
  end
end

[Called, Picked, Bound, Curried, Applied, Given, Fetching, Choosing, Listing, Defaulting, Presuming, Digging,
 Adding].each do |k|
  a = k.new(2)
  b = [k.new(1), k.new(2)]
  p [k, all(a, b[1]), all(a, b[0]), all(a, a), a == b[1], b.include?(a), a <=> a]
end
