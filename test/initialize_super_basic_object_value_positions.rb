# A super from an initialize into BasicObject#initialize with a count it
# cannot take raises ArgumentError in every position its value sits in: a
# statement, a value, a rescue modifier's (a Symbol, a String, a Float
# fallback), a block's value, a branch of a conditional, the tail.
class A; attr_reader :r; def initialize(x) = @r = (super(x) rescue :err); end
class B; attr_reader :v; def initialize(a) = (@v = [1].map { (super(a) rescue $!.message) }); end
class C; attr_reader :r; def initialize(x) = @r = (x ? super() : (super(x) rescue :err)); end
class D; attr_reader :r; def initialize(x) = @r = (super(x) rescue 3.5); end
class E; attr_reader :r; def initialize(x) = @r = (super(x, x) rescue [$!.class, 1]); end
class F; attr_reader :r; def initialize(x) = @r = (super(x) rescue 5) + 1; end
class G; def initialize(x) = super(x); end
class H
  attr_reader :m
  def initialize(x)
    super(x)
  rescue ArgumentError => e
    @m = e.message
  end
end
class I; attr_reader :r; def initialize(x) = @r = super(x); end
p A.new(nil).r, B.new(1).v, C.new(true).r, C.new(nil).r, D.new(1).r, E.new(1).r, F.new(1).r
p((G.new(1) rescue $!.message), H.new(1).m, (I.new(1).r rescue $!.message))
r = (1.method(:succ).call(1, 2) rescue :e)
p r, ([1].first(1, 2) rescue $!.message)
