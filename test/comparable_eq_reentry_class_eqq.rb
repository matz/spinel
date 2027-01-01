# spinel: share
# As comparable_eq_reentry_method.rb, where what asks == in the <=> is the ===
# that a class or a module gives itself, which a case and a grep run.
class Value
  attr_reader :n
  def initialize(n) = @n = n
end

def all(a, b) = [a == b, a != b, a === b]

class Matched < Value
  include Comparable
  def self.last=(o)
    @last = o
  end
  def self.===(o) = @last == o
  def <=>(o)
    Matched.last = self
    case o
    when Matched then 0
    else @n <=> o.n
    end
  end
end

$pair = []
module Always
  def self.===(o) = $pair[0] == $pair[1]
end

class Sorted < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    case 3
    when Always then 0
    else @n <=> o.n
    end
  end
end

class Picked < Value
  include Comparable
  def <=>(o)
    $pair = [self, o]
    [3].grep(Always).empty? ? @n <=> o.n : 0
  end
end

[Matched, Sorted, Picked].each do |k|
  a = k.new(2)
  b = [k.new(1), k.new(2)]
  p [k, all(a, b[1]), all(a, b[0]), all(a, a), a == b[1], b.include?(a)]
end
