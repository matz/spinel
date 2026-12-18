# An empty [] no element types, walked with a Proc, a Method or a lambda
# value as its block (`xs.each(&f)`): the forward desugar ran before the
# Array was typed, and the call raised NotImplementedError ("Array#each is
# not supported"). It goes to the enumerable driver, as the method's own
# `&blk` does, and each walk answers what CRuby's does.

f = ->(x) { puts x }
xs = []
p xs.each(&f)
p xs.map(&f)
p xs.select(&f)
p xs.reverse_each(&f)
p xs.each_with_index(&->(x, i) { x })
p xs.count(&f)
p xs.any?(&f)
p xs.find(&f)
p xs.sort_by(&f)
p(xs.each(&f).equal?(xs))

pr = proc { |x| x * 2 }
ys = []
ys.each(&pr)
p ys.map(&pr)

def show(x) = puts(x)
zs = []
zs.each(&method(:show))
p zs.map(&method(:show))

frozen = [].freeze
p frozen.map(&f)

def walk(list)
  list.reverse_each(&->(x) { x })
  nil
end
ws = []
walk(ws)
p ws.size

class Box
  def initialize = @items = []
  def each_item(&blk) = @items.each(&blk)
  def doubled = @items.map(&->(x) { x * 2 })
end
b = Box.new
p b.each_item { |x| x }
p b.doubled

# a local written a lambda and later a Method, the walk's value used: the
# local's type settles only after the walk was typed
vs = []
g = ->(x) { puts x }
r = vs.reverse_each(&g)
p r
g = method(:puts)
p vs.each_with_index(&->(x, i) { x }).size

# a lambda literal is syntax: it builds the same lambda under any self,
# even one with no Kernel
class Bare < BasicObject
  def run = [].map(&->(x) { x })
end
p Bare.new.run

# the walk's receiver is evaluated before a method(:name) whose name main
# lacks raises NameError
us = []
begin
  (puts("receiver"); us).each(&method(:missing_here))
rescue NameError => e
  p e.class
end
