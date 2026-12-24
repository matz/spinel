# A nil written to a class ivar in the block of Struct.new, Data.define,
# Class.new or Module.new reads back as nil.
K = Struct.new(:a) do
  def self.reg(x) = x
  @v = self.reg nil
  @w, @x = 1, reg(nil)
  @y = 2
  @y = reg(nil)
  @z = 3
  @z &&= reg(nil)
  @o = 4
  @o += 1
  def self.v = @v
  def self.w = @w
  def self.x = @x
  def self.y = @y
  def self.z = @z
end
D = Data.define(:a) do
  @v = nil
  @v = 1 if false
  def self.reg(x) = x
  @u = reg(nil)
  @u = 5 if ARGV.size > 0
  def self.v = @v
  def self.u = @u
end
C = Class.new do
  def self.reg(x) = x
  @v = reg(nil)
  @w = 1
  @w = reg(nil)
  def self.v = @v
  def self.w = @w
end
M = Module.new do
  def self.reg(x) = x
  @v = reg(5)
  @v = reg(nil)
  def self.v = @v
end
p K.v, K.w, K.x, K.y, K.z, D.v, D.u, C.v, C.w, M.v
p K.reg(4)
class P
  def self.reg(x) = x
  @v = reg(nil)
  def self.v = @v
  [1].each { @w = reg(nil) }
  def self.w = @w
end
S = Struct.new(:a) do
  def self.reg(x) = x
  [1].each { @q = reg(nil) }
  def self.q = @q
end
T = Struct.new(:a)
class T
  def self.reg(x) = x
  @v = reg(nil)
  def self.v = @v
end
p P.v, P.w, S.q, T.v
class K
  def self.reg(x) = x
  @z = 3
  @z &&= reg(nil)
  @o = 4
  @o ||= reg(nil)
  def self.z = @z
  def self.o = @o
  def initialize
    @a = 1
    @a &&= K.reg(nil)
  end
  attr_reader :a
end
p K.z, K.o, K.new.a
