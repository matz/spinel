# A reader read on a receiver of several classes is boxed: each class's
# ivar may be an Array of another kind. A method that pushes into the
# parameter it is passed stores into that class's Array as it is, so an
# Array that cannot hold the pushed kind has to be the general one. It was
# left typed, and the push raised TypeError.

class IntBox
  attr_reader :items
  def initialize = @items = [1]
end
class StrBox
  attr_reader :items
  def initialize = @items = ["b"]
end

# Struct members
SA = Struct.new(:items)
SB = Struct.new(:items)

# a module's reader
module HasRows
  attr_reader :rows
end
class LA
  include HasRows
  def initialize = @rows = [1.5]
end
class LB
  include HasRows
  def initialize = @rows = ["s"]
end

def fill(x) = x << 5
def fill_f(x) = x << 2.5

boxes = [IntBox.new, StrBox.new]
kept = boxes[1].items
boxes.each { |o| fill(o.items) }
p boxes.map(&:items), kept.equal?(boxes[1].items)

structs = [SA.new([1]), SB.new(["b"])]
structs.each { |o| fill(o.items) }
p structs.map(&:items)

lists = [LA.new, LB.new]
lists.each { |o| fill_f(o.rows) }
p lists.map(&:rows)

# A class whose ivar keeps a constructor argument that a caller passes as a
# declared Array[String] is left typed: widened, the call would have to copy
# the declared Array, and the push here only ever reaches the IntBox.
class KeepBox
  attr_reader :items
  def initialize(x) = @items = x
end
# @rbs (Array[String]) -> KeepBox
def make_keep(shared) = KeepBox.new(shared)
kb = make_keep(["k"])
pick = ARGV.size > 5 ? kb : IntBox.new
fill(pick.items)
p pick.items
p kb.items

# A Struct a helper builds from a declared Array[String] parameter is left
# typed: its constructor's argument is not a new Array, so the member cannot
# widen without a copy of the caller's (the push only ever reaches IntBoxH).
class IntBoxH
  attr_reader :items
  def initialize = @items = [1]
end
SH = Struct.new(:items)
def mk_h(a) = SH.new(a)
# @rbs (Array[String]) -> SH
def outer_h(s) = mk_h(s)
def fill_h(a) = a << 5
kh = outer_h(["k"])
pick_h = ARGV.size > 5 ? kh : IntBoxH.new
fill_h(pick_h.items)
p pick_h.items, kh.items

# A class whose ivar keeps a constructor argument a caller passes from a
# local widens with that local: the push lands in the caller's Array.
class OwnA
  attr_reader :items
  def initialize(x) = @items = x
end
class OwnB
  attr_reader :items
  def initialize = @items = ["b"]
end
def fill_o(x) = x << 5
ints = [1, 2]
owns = [OwnA.new(ints), OwnB.new]
owns.each { |o| fill_o(o.items) }
p ints, ints.sum
p owns.map(&:items), owns[0].items.equal?(ints)

# A Struct built by `k[a]` on a class value from a declared Array[String]
# parameter is a construction too, and its member is left typed.
class IntBoxK
  attr_reader :items
  def initialize = @items = [1]
end
SKK = Struct.new(:items)
# @rbs (Array[String]) -> untyped
def outer_k(s) = build_k(SKK, s)
def build_k(k, a) = k[a]
k1 = outer_k(["k"])
def fill_k(a) = a << 5
pick_k = ARGV.size > 5 ? k1 : IntBoxK.new
fill_k(pick_k.items)
p pick_k.items, k1.items
