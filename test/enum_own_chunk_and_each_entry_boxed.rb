# A class's own each_entry, chunk_while, slice_when, chunk, slice_before or slice_after answers for its object held in
# a boxed value, also where the answer goes straight to to_a.
class Own
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def each_entry = [:each_entry, yield(1)]
  def chunk_while = [:chunk_while, yield(1, 2)]
  def slice_when = [:slice_when, yield(1, 2)]
  def chunk = [:chunk, yield(1)]
  def slice_before = [:slice_before, yield(1)]
  def slice_after = [:slice_after, yield(1)]
end
L = [Own.new(1, 2), [4, 5], 3]
def entry(e) = e.each_entry { |x| x }
def whiles(e) = e.chunk_while { |x, y| y == x + 1 }.to_a
def whens(e) = e.slice_when { |x, y| y == x + 1 }.to_a
def runs(e) = e.chunk { |x| x > 4 }.to_a
def befores(e) = e.slice_before { |x| x > 4 }.to_a
def afters(e) = e.slice_after { |x| x > 3 }.to_a
def mapped(e) = e.chunk_while { |x, y| y == x + 1 }.map { |r| r }
p entry(L[0]), entry([4, 5]), entry({ a: 1 })
p whiles(L[0]), whiles(L[1]), whiles([4, 6])
p whens(L[0]), whens(L[1]), whens([4, 6])
p runs(L[0]), runs(L[1]), runs([4, 6])
p befores(L[0]), befores(L[1]), befores([4, 6])
p afters(L[0]), afters(L[1]), afters([4, 6])
p mapped(L[0]), mapped(L[1]), mapped([4, 6])
