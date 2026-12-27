begin
  module Enumerable
    def own_thing = :own
  end
ensure
  nil
end
module Comparable
  begin
    def lohi(o) = (self < o ? :lo : :hi)
  ensure
    nil
  end
end
p (1..3).own_thing, [1].own_thing
p "a".lohi("b"), 3.lohi(2)

unless ARGV.size > 99
  class Base
    attr_reader :v
    def initialize(x) = @v = x
    def reload(x) = initialize(x)
  end
end
class Base
  begin; def initialize(x) = @v = -x; ensure; nil; end
end
b = Base.new(1)
b.reload(2)
p b.v

v = begin
  40 + 2
ensure
  :ignored
end
p v
