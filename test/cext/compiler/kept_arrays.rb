# frozen_string_literal: true
# What C does with the Array or Hash it is given: adds to it, keeps it and
# hands it back, yields it or its elements. Another class's object that comes
# in that way answers with its own method.
require_relative 'kept_arrays'

class KaA
  def v = :a
end
class KaB
  def v = :b
end
class KaC
  def v = :c
end
class KaD
  def v = :d
end

a = [KaA.new]
CextKept.add(a, KaB.new)
p a.last.v
b = [KaA.new]
CextKept.add_all(b, [KaC.new])
p b.last.v
h = { k: KaA.new }
CextKept.put(h, :z, KaB.new)
p h[:z].v
k = [KaA.new]
CextKept.keep(k)
CextKept.keep_more(KaD.new)
p k.last.v, CextKept.kept_ary.last.v
CextKept.kept_ary << KaC.new
p k.last.v
y = [KaA.new]
CextKept.hand(y) { |q| q << KaB.new }
p y.last.v
CextKept.hand_kept { |q| q.push(KaB.new) }
p k.last.v
CextKept.each([KaA.new, KaD.new]) { |x| p x.v }
CextKept.each([[KaA.new], [KaC.new]]) { |x| x << KaD.new; p x[0].v, x[1].v }
CextKept.rest_each(KaB.new, KaC.new) { |x, i| p [x.v, i] }
r = [KaA.new]
CextKept.rest_each(r) { |x, i| x.concat([KaD.new]) }
p r.last.v

# A C store into a seeded row must reach the table, even after Ruby's push.
class CextSeedRows
  # @rbs @rows: Array[Array[String]]

  def initialize
    @rows = [[]]
  end
  def edit
    @rows[0] << "a"
    CextKept.add(@rows[0], "b")
    p @rows
  end
end
CextSeedRows.new.edit
