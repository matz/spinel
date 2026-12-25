# A `def` in class Proc answers on a curried Proc, in a program with a def of
# Object as well.
class Object
  def zz = 1
end
class Proc
  def call(*a) = "own call"
  def source_location = "own source_location"
end

def run(q)
  p q.call(1)
  p q.source_location
  p q.zz
end
run(proc { |x, y| x }.curry)
