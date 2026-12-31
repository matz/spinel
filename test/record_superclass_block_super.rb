# `class R < Struct.new(:a) { def z = 7 }` with a z of R's own that calls super: the block's methods are the
# anonymous class's, not R's.
class R1 < Struct.new(:a) do
    def z = 7
    def a = 8
  end
  def z = [super]
  def a = [super]
end
p R1.new(4).z, R1.new(4).a
class R2 < Struct.new(:a) do
    def z = 7
  end
  def z = [super]
end
p R2.new(4).z
class R3 < Struct.new(:a) { def z = 7 }
  def y = z
end
p R3.new(4).y, R3.new(5).z
class R4 < Struct.new(:a) { def a = 8 }
  def a = [super]
end
p R4.new(4).a
class R5 < Struct.new(:a)
  def a = [super]
  def to_s = "R5" + super
end
p R5.new(4).a, R5.new(4).to_s
class R6 < Struct.new(:a) do
    def self.mk(x) = new(x + 1)
    def initialize(a) = super(a * 2)
  end
  def self.mk(x) = super(x)
  def initialize(a)
    super(a + 1)
    @q = 1
  end
end
p R6.mk(1), R6.new(3).a
class R7 < Data.define(:a) { def z = a + 1 }
  def z = [super]
end
p R7.new(4).z, R7.new(a: 4).with(a: 6).z
module Outer8
  K = 3
  class R8 < Struct.new(:a, :b, keyword_init: true) do
      def z = a + K
      def to_s = "s" + a.to_s
    end
    def z = super + 1
    def to_s = "<" + super + ">"
  end
end
r = Outer8::R8.new(a: 1, b: 2)
p r, r.z, r == Outer8::R8.new(a: 1, b: 2), r.to_h, r.members, Outer8::R8.members
puts r
p Outer8::R8.name, r.class, r.is_a?(Struct), Outer8::R8.instance_methods(false).sort
p Outer8.constants.sort
p r.method(:z).owner
