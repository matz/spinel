module Base
  def tag(n) = "Base #{n}"
end
module T
  include Base
  def on_a(n) = "T a #{n} #{__method__}"
  alias on_b on_a
  alias on_x on_b
  def tag(n) = "T+" + super
  alias tag2 tag
end
class C
  include T
  def on_b(n) = "C b+" + super
  def on_x(n) = "C x+" + super
  def tag2(n) = "C+" + super
end
class D
  include T
  def on_a(n) = "D a"
  def on_b(n) = "D b+" + super(n + 1)
end
class E
  include T
  def on_b(n) = "E b"
end
c = C.new
p c.on_a(1), c.on_b(2), c.on_x(3), c.tag2(4), c.tag(5)
d = D.new
p d.on_a(1), d.on_b(2), d.on_x(3)
p E.new.on_b(1), E.new.on_x(2)
p C.instance_method(:on_b).super_method&.owner

# the module included last answers first, by an alias or by a method of its own
module First
  def f = "first"
  alias on_b f
end
module Last
  def l = "last"
  alias on_b l
end
module OwnFirst
  def on_b = "first own"
end
module OwnLast
  def on_b = "last own"
end
class AliasAlias
  include First
  include Last
  def on_b = "own+" + super
end
class AliasAliasRev
  include Last
  include First
  def on_b = "own+" + super
end
class OwnAlias
  include OwnFirst
  include Last
  def on_b = "own+" + super
end
class AliasOwn
  include First
  include OwnLast
  def on_b = "own+" + super
end
p AliasAlias.new.on_b, AliasAliasRev.new.on_b, OwnAlias.new.on_b, AliasOwn.new.on_b

# a later module's reader or writer answers ahead of an earlier alias
module ReaderLast
  attr_reader :on_b
end
module WriterLast
  attr_writer :on_b
end
module WriterAlias
  def put(v) = (@put = v)
  alias on_b= put
end
class AliasReader
  include First
  include ReaderLast
  def initialize = @on_b = "reader"
  def on_b = "own+" + super
end
class AliasWriter
  include WriterAlias
  include WriterLast
  def on_b=(v)
    super
    @seen = v
  end
  def seen = [@on_b, @put, @seen]
end
w = AliasWriter.new
w.on_b = 5
p AliasReader.new.on_b, w.seen

# of two aliases a module makes of the name, the later one
module Twice
  def f = "first"
  def g = "last"
  alias on_b f
  alias on_b g
end
class AliasTwice
  include Twice
  def on_b = "own+" + super
end
p AliasTwice.new.on_b
