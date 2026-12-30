# main has no `attr`, `attr_reader` or `module_function`, which are a Module's: a top-level def of such a name is
# what a call at the top level runs, as a statement too.
def attr(o) = p([:attr, o])
def attr_reader(*o) = p([:reader, o])
def attr_accessor(o, k: 1) = p([:accessor, o, k])
def module_function(o) = p([:mf, o])
attr(1)
attr :sym
attr_reader :a, :b
attr_accessor(2, k: 3)
module_function(4)
x = attr(5)
p x
[6].each { |q| attr(q) }
attr(7) if x
begin
  attr_reader(8)
end
self.attr(9)
def go = attr(10)
go
class K
  attr_reader :v
  attr_accessor :w
  def initialize = @v = 11
  def z = attr(12)
end
k = K.new
k.w = 13
p k.v, k.w
k.z
L = Class.new { attr_reader :u }
p L.new.u
K.class_eval { attr_reader :t }
p k.t
