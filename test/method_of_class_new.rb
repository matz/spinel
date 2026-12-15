# A Method of a class's `new` that the program does not define (Class#new):
# called, passed as a block, stored, handed on, made a proc, and read.
class MnK
  attr_reader :v
  def initialize(a) = @v = a
end
class MnSub < MnK
  def initialize(a, b = 1) = super(a + b)
end
class MnNoInit; end
class MnKw
  attr_reader :s
  def initialize(a, b = 2, *r, k:, o: 5, **rest, &blk)
    @s = [a, b, r, k, o, rest, blk ? blk.call : nil]
  end
end
module MnNs
  class Inner
    attr_reader :z
    def initialize(z) = @z = z
  end
end
class MnErr < StandardError
  def initialize(msg = "my default") = super
end
class MnBlk
  attr_reader :v
  def initialize(n) = @v = yield(n)
end
m = MnK.method(:new)
p m.name, m.arity, m.owner, m.parameters, m.source_location, m
p m.unbind, m.inspect
p m == MnK.method(:new), m.eql?(MnK.method(:new)), m.hash == MnK.method(:new).hash
p m == MnSub.method(:new)
p m.call(3).v, m.(4).v, m[5].v, m.to_proc.call(6).v
p [1, 2].map(&m).map(&:v), [1, 2].map(&MnSub.method(:new)).map(&:v)
p MnSub.method(:new).call(1, 10).v, MnSub.method(:new).call(1).class
p MnNoInit.method(:new).call.class
kw = MnKw.method(:new)
p kw.call(1, k: 2).s
p kw.call(1, 2, 3, 4, k: 5, o: 6, z: 7) { :blk }.s
p MnNs::Inner.method(:new).call(8).z
e = MnErr.method(:new)
p e.call.message, e.call("x").message
p MnBlk.method(:new).call(4) { |n| n * 2 }.v
p MnK.public_method(:new).call(9).v
begin
  m.call
rescue ArgumentError => ex
  p ex.message
end
begin
  m.call(1, 2)
rescue ArgumentError => ex
  p ex.message
end
begin
  kw.call(1)
rescue ArgumentError => ex
  p ex.message
end
p((case 1 when m then :hit else :miss end))
h = { k: MnK.method(:new), s: MnSub.method(:new) }
p h[:s].call(2).v, h.transform_values { |f| f.call(1).class }
def build(f, *a) = f.call(*a)
p build(MnK.method(:new), 11).v
def keep(x) = x
p keep(MnK.method(:new)).call(1).v
c = m.curry
p c.(12).v
p (m >> ->(o) { o.v * 2 }).call(7)
p [5, 6].each_with_index.map(&MnSub.method(:new)).map(&:v)
p m.to_proc.lambda?, m.to_proc.arity
fs = [MnK, MnSub].map { |k| k.name }
p fs
p m.unbind == MnSub.method(:new).unbind, m.unbind == MnK.method(:new).unbind
p m.owner == Class, m.unbind.name
hh = { m => 1 }
p hh[MnK.method(:new)], hh[MnSub.method(:new)], m.hash == MnSub.method(:new).hash
us = [MnK, MnSub].map { |k| k.method(:new) }
p us[0] == us[1], us[0].unbind == us[1].unbind, us.map { |u| u.call(1).class }
# in a class method, on self: the class the call is on, or one below it
class MnSelf
  attr_reader :v
  def initialize(a) = @v = a
  def self.maker = method(:new)
  def self.maker2 = self.method(:new)
  def self.build(*a) = [a].map { |x| method(:new).call(*x) }
end
class MnSelfSub < MnSelf; end
class MnSelfSub2 < MnSelfSub
  def initialize(a) = super(a * 2)
end
p MnSelf.maker.call(1).v, MnSelfSub.maker.call(2).class, MnSelfSub2.maker2.call(3).v, MnSelfSub2.maker.call(1).class
p MnSelf.maker, MnSelfSub.maker2, MnSelf.maker == MnSelf.method(:new), MnSelfSub.maker == MnSelf.maker
p MnSelfSub2.build(4).first.v
# an exception class, a Struct and a Data class
class MnErr2 < StandardError
  attr_reader :code
  def initialize(m = "dflt", code: 3) = (super(m); @code = code)
end
class MnErr3 < ArgumentError; end
p MnErr2.method(:new).call("m", code: 9).code, MnErr2.method(:new).call.message, MnErr3.method(:new).call("z").message
begin
  raise MnErr3.method(:new).call("boom")
rescue ArgumentError => e
  p e.message
end
MnS = Struct.new(:a, :b, keyword_init: true)
MnS2 = Struct.new(:a, :b)
class MnP3 < Struct.new(:x, :y); end
MnD = Data.define(:x)
p MnS.method(:new).call(a: 1, b: 2), MnS2.method(:new).call(1), [[1, 2]].map { |x| MnS2.method(:new).call(*x) }
p MnP3.method(:new).call(1, 2).y, MnD.method(:new).call(x: 1), MnD.method(:new).call(2)
