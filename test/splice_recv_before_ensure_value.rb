# A splice store reads its receiver before a value whose begin/ensure
# runs ahead of the store: a value that replaces the receiver leaves
# the store in the old Array.
class B
  attr_accessor :s, :n, :m
  def initialize
    @s = [+"p", +"q"]
    @n = [1, 2, 3]
    @m = [1, "x", :y]
  end
  def swap! = (@s = [+"s"]; @n = [9]; @m = [:z])
end
b = B.new
b.s[0, 1] = (b.swap!; begin; "w"; ensure; nil; end)
p b.s
b = B.new
b.n[0..1] = (b.swap!; begin; [7]; ensure; nil; end)
p b.n
b = B.new
b.m[1, 1] = (b.swap!; begin; 5; ensure; nil; end)
p b.m
b = B.new
b.s[0, 1] = (b.swap!; "w")
p b.s
a = [1, 2, 3]
a[0, 2] = (a = [8, 8]; begin; [4]; ensure; nil; end)
p a
@x = [1, 2]
r = (@x[1, 1] = (@x = [0]; begin; [5, 6]; ensure; nil; end))
p r, @x
def mk(log) = (log << :mk; [1, 2])
log = []
v = [log.size, mk(log)[0, 1] = (log << :v; begin; [3]; ensure; nil; end)]
p v, log
