# A clone that hands every argument on (`*a, **kw`, `(...)`, a bare super)
# passes freeze: to Object#clone, and a positional argument still raises.
class Rest
  attr_reader :v
  def initialize(v) = @v = v
  def clone(*args, **opts, &blk)
    c = super(*args, **opts, &blk)
    c.v << :rest unless c.frozen?
    c
  end
end
class Fwd
  attr_reader :v
  def initialize(v) = @v = v
  def clone(...) = super(...)
end
class Sub < Fwd
  def clone(...)
    super
  end
end
class Bare
  attr_reader :v
  def initialize(v) = @v = v
  def clone(*, **)
    super
  end
end
[Rest.new([1]), Fwd.new([2]), Sub.new([3]), Bare.new([4])].each do |o|
  p [o.clone.frozen?, o.clone(freeze: true).frozen?]
  o.freeze
  p [o.clone.frozen?, o.clone(freeze: false).frozen?, o.v]
end
r = Rest.new([1])
begin
  r.clone(1)
rescue ArgumentError => e
  p e.message
end
f = Fwd.new([1])
begin
  f.clone(1, 2)
rescue ArgumentError => e
  p e.message
end
