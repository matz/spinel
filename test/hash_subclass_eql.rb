# spinel: share
# `eql?` of a Hash subclass's object, on the object itself, as an element of an
# Array or a Hash that is compared, and as a member of a Struct, Data or
# OpenStruct: the `eql?` the class defines decides, and without one Hash's own,
# false for any other kind of value. The class's `==` is never asked.
require "ostruct"

class Both < Hash
  def ==(o) = true
  def eql?(o) = true
end
class EqOnly < Hash
  def ==(o) = true
  def eql?(o) = false
end
class EqlOnly < Hash
  def ==(o) = false
  def eql?(o) = true
end
class NoEql < Hash
  def ==(o) = true
end
class Bare < Hash
end
class Up < Hash
  def ==(o) = true
  def eql?(o) = super
end
class Num < Hash
  def ==(o) = false
  def eql?(o) = o.is_a?(Integer) || super
end
class NumBelow < Num
end
# Its `==` asks `eql?`, which must not ask the `==` again.
class ByEql < Hash
  def ==(o) = eql?(o)
end

p Both.new.eql?(2), EqOnly.new.eql?(2), EqlOnly.new.eql?(2), NoEql.new.eql?(2)
p Bare.new.eql?(2), Up.new.eql?(2), Num.new.eql?(2), Num.new.eql?("2"), NumBelow.new.eql?(2)
p [Both.new].eql?([2]), [EqOnly.new].eql?([2]), [EqlOnly.new].eql?([2]), [NoEql.new].eql?([2])
p [Bare.new].eql?([2]), [Up.new].eql?([2]), [Num.new].eql?([2]), [Num.new].eql?(["2"]), [NumBelow.new].eql?([2])
p ByEql.new.eql?(2), ByEql.new == 2, ByEql.new == {}, [ByEql.new].eql?([2]), [ByEql.new] == [2]

all = [Both.new, EqOnly.new, EqlOnly.new, NoEql.new, Bare.new, Up.new, Num.new, NumBelow.new, ByEql.new]
filled = Bare.new
filled[:a] = 1
[2, "2", nil, :a, 1.5, [], {}, { a: 1 }, filled, Both.new, Object.new].each do |o|
  p all.map { |h| h.eql?(o) }, all.map { |h| [h].eql?([o]) }, all.map { |h| { k: h }.eql?({ k: o }) }
end
p all.map { |h| [1, [h]].eql?([1, [2]]) }, all.map { |h| { 1 => { "a" => h } }.eql?({ 1 => { "a" => 2 } }) }

Box = Struct.new(:held)
Card = Data.define(:held)
p Box.new(Both.new).eql?(Box.new(2)), Card.new(Both.new).eql?(Card.new(2)), Box.new(NoEql.new).eql?(Box.new(2))
[2, "2", nil, [], {}, { a: 1 }, Both.new, Object.new].each do |o|
  p all.map { |h| Box.new(h).eql?(Box.new(o)) }, all.map { |h| Card.new(h).eql?(Card.new(o)) }
  p all.map { |h| OpenStruct.new(held: h).eql?(OpenStruct.new(held: o)) }, all.map { |h| Box.new([h]).eql?(Box.new([o])) }
end

# On the right-hand side it is an operand like any Hash.
p all.map { |h| {}.eql?(h) }, all.map { |h| [{}].eql?([h]) }, all.map { |h| [2].eql?([h]) }, all.map { |h| [nil].eql?([h]) }
p all.map { |h| Box.new(2).eql?(Box.new(h)) }, all.map { |h| Card.new({}).eql?(Card.new(h)) }

# Hash's own method does not ask the class's again, however it is reached.
module Two
  def eql?(o) = o == 2 || super
end
class Mixed < Hash
  include Two
  def eql?(o) = super
end
class Ahead < Hash
  prepend Two
  def ==(o) = true
end
class Bound < Hash
  def eql?(o) = o == 2 || Hash.instance_method(:eql?).bind_call(self, o)
end
class Kept < Hash
  alias hash_eql? eql?
  def eql?(o) = o == 2 || hash_eql?(o)
end
[Mixed.new, Ahead.new, Bound.new, Kept.new].each do |h|
  p [2, 3, nil, {}, { a: 1 }, h].map { |o| [h.eql?(o), h.method(:eql?).call(o), [h].eql?([o]), Box.new(h).eql?(Box.new(o))] }
end

# Until a later def has run, a class has Hash's.
class Late < Hash
  def ==(o) = true
end
late = Late.new
p [late].eql?([2]), Box.new(late).eql?(Box.new(2)), [late].eql?([{}])
class Late
  def eql?(o) = o == 2 || super
end
p [late].eql?([2]), Box.new(late).eql?(Box.new(2)), [late].eql?([{}]), [late].eql?([3]), late.eql?(2), late.eql?(3)

# What the `eql?` does is done once for each compare.
class Loud < Hash
  def eql?(o)
    puts "eql? #{o.inspect}"
    super
  end
end
p Loud.new.eql?(2), [Loud.new].eql?([2]), [Loud.new].eql?([{}]), { a: Loud.new }.eql?({ a: nil })
p Box.new(Loud.new).eql?(Box.new(1)), Card.new(Loud.new).eql?(Card.new({}))
same = Loud.new
p [same].eql?([same])

# One that holds itself ends.
knot = Num.new
knot[:me] = knot
other = Num.new
other[:me] = other
p knot.eql?(2), [knot].eql?([2]), [knot].eql?([knot])
