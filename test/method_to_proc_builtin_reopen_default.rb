# A Method of a method a program adds to Array, whose optional parameter's
# default reads an ivar of the receiver: called through its Proc with an
# argument, the argument binds; with none, the default reads the ivar.
class Array
  def pick(a = @x) = a
  def mark(v) = (@x = v)
end

a = [1]
a.mark(:q)
am = a.method(:pick)
p am.call, am.call(4)
pr = am.to_proc
p pr.call, pr.call(5)
p [7].method(:pick).to_proc.call(6)
b = [2]
b.mark(:r)
bm = b.method(:pick)
p bm.call, bm.to_proc.call(5)
