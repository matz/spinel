# An override of a class whose self is unboxed, which hands its block an argument that may be an Array or a Hash
class Float
  def instance_exec(a, &b) = b.call(a)
end
class Symbol
  def instance_exec(a, *r) = yield(a, *r)
end
class FalseClass
  def instance_exec(*r, z, &b) = b.call(*r, z)
end
p 1.5.instance_exec([1, 2]) { |x| x }
p :q.instance_exec(1, 2) { |x, y| [x, y] }
p false.instance_exec(1, &:to_s)
