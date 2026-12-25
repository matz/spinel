# A `def` in class Proc answers on a curried Proc, in a program with a def of
# Object as well.
class Object
  def zz = 1
end
class Proc
  def [](*a) = "own []"
end

def run(q)
  p q[2]
  p q.zz
end
run(proc { |x, y| x }.curry)
