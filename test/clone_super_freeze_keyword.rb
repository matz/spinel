# A class's own clone that hands its freeze: on by super, bare, spelled or by a `**`: Kernel#clone checks the value as the
# call runs. A Struct's, an Array's and an exception's go the same way, and a boxed receiver's literal freeze: runs it too.
class K1
  attr_reader :v
  def initialize(v) = @v = v
  def clone(freeze: nil) = super(freeze: freeze)
end
k = K1.new([3])
k2 = K1.new([4]).freeze
p(([k.clone.frozen?, k2.clone.frozen?, k2.clone(freeze: false).frozen?, k.clone(freeze: true).frozen?, k.clone.v]))
class K2
  attr_reader :v
  def initialize(v) = @v = v
  def clone(freeze: nil) = super
end
k = K2.new([3])
k2 = K2.new([4]).freeze
p(([k.clone.frozen?, k2.clone.frozen?, k2.clone(freeze: false).frozen?, k.clone(freeze: true).frozen?, k.clone.v]))
class K3
  attr_reader :v
  def initialize(v) = @v = v
  def clone(freeze: true) = super
end
k = K3.new([3])
k2 = K3.new([4]).freeze
p(([k2.clone.frozen?, k2.clone(freeze: false).frozen?]))
class K4
  attr_reader :v
  def initialize(v) = @v = v
  def clone(**kw) = super(**kw)
end
k = K4.new([3])
k2 = K4.new([4]).freeze
p(([k.clone.frozen?, k2.clone.frozen?, k2.clone(freeze: false).frozen?]))
class K5
  attr_reader :v
  def initialize(v) = @v = v
  def clone(**) = super(**)
end
k = K5.new([3])
k2 = K5.new([4]).freeze
p(([k.clone.frozen?, k2.clone.frozen?, k2.clone(freeze: false).frozen?]))
class K6
  attr_reader :v
  def initialize(v) = @v = v
  def clone(freeze: nil); c = super; c.instance_variable_set(:@v, [9]); c; end
end
k = K6.new([3])
k2 = K6.new([4]).freeze
p(([k.clone.v, k.v]))
class K7
  attr_reader :v
  def initialize(v) = @v = v
  def clone(freeze: nil) = super
end
class L7 < K7
  def hi = 1
end
k = K7.new([3])
k2 = L7.new([4]).freeze
p(([(k.clone(freeze: 3) rescue [$!.class, $!.message])]))
class K8
  attr_reader :v
  def initialize(v) = @v = v
  def clone(**kw) = super
end
class L8 < K8
  def hi = 1
end
k = K8.new([3])
k2 = L8.new([4]).freeze
p(([(k.clone(foo: 3) rescue [$!.class, $!.message])]))
class K9
  attr_reader :v
  def initialize(v) = @v = v
  def clone(freeze: false) = freeze ? super() : super(freeze: false)
end
class L9 < K9
  def hi = 1
end
k = K9.new([3])
k2 = L9.new([4]).freeze
p(([k2.clone.frozen?, k2.clone(freeze: true).frozen?]))
class K10
  attr_reader :v
  def initialize(v) = @v = v
  def initialize_copy(o); @v = o.v + [0]; end; def clone(freeze: nil) = super
end
class L10 < K10
  def hi = 1
end
k = K10.new([3])
k2 = L10.new([4]).freeze
p(([k.clone.v, k2.clone.v, k.dup.v, k2.clone.frozen?]))
class K11
  attr_reader :v
  def initialize(v) = @v = v
  def initialize_clone(o, freeze: nil); super; @v = [freeze]; end; def clone(freeze: nil) = super
end
class L11 < K11
  def hi = 1
end
k = K11.new([3])
k2 = L11.new([4]).freeze
p(([k.clone.v, k2.clone.v, k2.clone(freeze: false).v, k2.clone(freeze: true).v]))
Pt = Struct.new(:x) do
  def clone(freeze: nil) = super
end
class S2 < Struct.new(:a)
  def clone(freeze: true) = super
end
class Ar < Array
  def clone(freeze: nil) = super
end
module Mx
  def clone(freeze: nil) = super
end
class Mk
  include Mx
end
class Ex < StandardError
  def clone(freeze: nil) = super
end
f = [nil, true, false]
[Pt.new(1), S2.new(2), Ar.new([3]), Mk.new, Ex.new("m")].each do |o|
  p [o.class, o.clone.class, f.map { |z| o.clone(freeze: z).frozen? }]
end
p Mk.new.freeze.clone.frozen?, Pt.new(1).freeze.clone(freeze: false).frozen?
class Pt3 < Struct.new(:x)
  def clone = super
  def dup = super
end
p Pt3.new(1).clone.x, Pt3.new(1).dup.x
class A9 < Array
  def clone(freeze: nil) = super
  def dup = super
end
p A9.new([1]).clone
Rc = Struct.new(:x) do
  def initialize_copy(o) = self.x = o.x + [0]
  def dup = super.tap { |c| c.x << 1 }
end
r = Rc.new([5])
p r.dup, r.freeze.clone.frozen?, r.dup.frozen?
Dt = Data.define(:x) do
  def dup = super
  def clone(freeze: nil) = super
end
p Dt.new(1).dup, Dt.new(1).clone.frozen?
