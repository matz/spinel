# A reopened Enumerable's method is the call's where the class has none, blockless too.
module Enumerable
  def minmax = :pminmax
  def count(*a) = [:pcount, a]
  def all? = :pall
  def none? = :pnone
  def one? = :pone
  def cycle = :pcycle
  def find_index(*) = :pfind_index
  def each_with_index = :pewi
  def inject(*a) = [:pinject, a]
  def reduce(*a) = [:preduce, a]
end
h = {b: 2, a: 1}
p h.minmax, h.count, h.count(1), h.all?, h.none?, h.one?, h.cycle, h.find_index, h.each_with_index
p h.inject, h.inject(:+), h.reduce, h.reduce(0)
a = [1, 2]
p a.minmax, a.count, a.all?, a.find_index(2), a.inject
r = 1..3
p r.minmax, r.count, r.all?, r.inject
