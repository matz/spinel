# spinel: share
# As comparable_eq_reentry_method.rb, where what asks == in the <=> is a builtin
# that compares elements, a case, a pattern, a block, a proc or a method called
# back: the outermost Comparable#== is false, and nothing recurs without end.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def with(o) = yield(self, o)
  def on(o, &b) = with(o, &b)
end

def all(a, b) = [a == b, a != b, a === b]

class Including < Value
  include Comparable
  def <=>(o) = [self].include?(o) ? 0 : @n <=> o.n
end

class Indexing < Value
  include Comparable
  def <=>(o) = [o].index(self) || (@n <=> o.n)
end

class Deleting < Value
  include Comparable
  def <=>(o) = [o].delete(self) ? 0 : @n <=> o.n
end

class Counting < Value
  include Comparable
  def <=>(o) = [o].count(self) - 1
end

class Listed < Value
  include Comparable
  def <=>(o) = [self] == [o] ? 0 : @n <=> o.n
end

class Hashed < Value
  include Comparable
  def <=>(o) = { a: self } == { a: o } ? 0 : @n <=> o.n
end

class Tripled < Value
  include Comparable
  def <=>(o) = self === o ? 0 : @n <=> o.n
end

class Cased < Value
  include Comparable
  def <=>(o)
    case o
    when self then 0
    else @n <=> o.n
    end
  end
end

# a String's ===, which asks the object back
class Named < Value
  include Comparable
  def to_str = "named"
  def <=>(o)
    case self
    when "other" then 0
    else @n <=> o.n
    end
  end
end

class Pinned < Value
  include Comparable
  def <=>(o)
    me = self
    case o
    in ^me then 0
    else @n <=> o.n
    end
  end
end

Pair = Struct.new(:a)
class Boxed < Value
  include Comparable
  def <=>(o) = Pair.new(self) == Pair.new(o) ? 0 : @n <=> o.n
end

SAME = ->(a, b) { a == b }
class Called < Value
  include Comparable
  def <=>(o) = SAME.call(self, o) ? 0 : @n <=> o.n
end

class Blocked < Value
  include Comparable
  def <=>(o) = on(o) { |a, b| a == b } ? 0 : @n <=> o.n
end

class Given < Value
  include Comparable
  def <=>(o) = with(o, &SAME) ? 0 : @n <=> o.n
end

class Searched < Value
  include Comparable
  def <=>(o) = [self].any? { |x| x == o } ? 0 : @n <=> o.n
end

class Sent < Value
  include Comparable
  def <=>(o) = public_send([:==, :!=][0], o) ? 0 : @n <=> o.n
end

class Bound < Value
  include Comparable
  def <=>(o) = method(:==).call(o) ? 0 : @n <=> o.n
end

BY_PAIR = Hash.new { |h, k| k[0] == k[1] ? 0 : k[0].n - k[1].n }
class Looked < Value
  include Comparable
  def <=>(o) = BY_PAIR[[self, o]]
end

# a writer, a to_s, a coerce
class Written < Value
  include Comparable
  def last = @last
  def last=(o)
    @last = self == o ? nil : o
  end
  def <=>(o)
    self.last = o
    @n <=> o.n
  end
end

class Shown < Value
  include Comparable
  def to_s = self == @last ? "same" : "other"
  def <=>(o)
    @last = o
    "#{self}" == "same" ? 0 : @n <=> o.n
  end
end

class Coerced < Value
  include Comparable
  attr_writer :last
  def coerce(x) = [x, self == @last ? 0 : @n]
  def <=>(o)
    o.last = self
    5 - o <=> 0
  end
end

[Including, Indexing, Deleting, Counting, Listed, Hashed, Tripled, Cased, Named, Pinned, Boxed, Called, Blocked, Given,
 Searched, Sent, Bound, Looked, Written, Shown, Coerced].each do |k|
  a = k.new(2)
  b = [k.new(1), k.new(2)]
  p [k, all(a, b[1]), all(a, b[0]), all(a, a), a != b[1], b.include?(a)]
end
