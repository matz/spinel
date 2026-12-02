# Hash widening follows ivars (including attr_reader/attr_writer and locals),
# globals, class variables, constants, multiple-assignment targets, `then`
# blocks, and overridden methods through the shared SrcWalk/slot_write_walk.

def put(h, k, v)
  h[k] = v
end

def make_hash
  { a: 1 }
end

class Box
  attr_accessor :h
  def initialize
    m = { a: 1 }
    @h = m
  end
  def via_local
    x = @h
    put(x, 1, "ivar")
    @h
  end
end

b = Box.new
p b.via_local
put(b.h, 2, "reader")
p b.h
b.h = { z: 9 }
put(b.h, 3, "writer")
p b.h

$gh = { a: 1 }
$gh ||= { b: 2 }
def get_gh = $gh
put(get_gh, 1, "global")
p $gh

class Holder
  @@ch = make_hash
  def self.run
    put(@@ch, 1, "cvar")
    @@ch
  end
end
p Holder.run

TOP_H = make_hash
put(TOP_H, 1, "const")
p TOP_H

module Mod
  SCOPED_H = make_hash
end
put(Mod::SCOPED_H, 1, "scoped")
p Mod::SCOPED_H

h1, h2 = { a: 1 }, { b: 2 }
put(h1, 1, "masgn")
p [h1, h2]

t = 1.then { { a: 1 } }
put(t, 1, "then")
p t

class Noise
  def bag = 42
end
class Base
  def bag = { a: 1 }
end
class Sub < Base
  def bag = { b: 2 }
end
p Noise.new.bag
[Base.new, Sub.new].each do |o|
  h = o.bag
  put(h, 1, "ovr")
  p h
end

class RecA
  def initialize(n) = @n = n
  def rbag
    @n ? @n.rbag : { a: 1 }
  end
end
class RecB
  def rbag = { b: 2 }
end
[RecA.new(RecB.new), RecB.new].each do |o|
  h = o.rbag
  put(h, 1, "rec")
  p h
end
