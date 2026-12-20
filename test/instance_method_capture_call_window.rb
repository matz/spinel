# The helper cannot run until after A installs its own method. Its
# definition point alone would expose an unreachable builtin answer.
class A
  include Enumerable
end
class B
  def map = :other
end
def capture(k) = k.instance_method(:map)
class A
  def map = :mine
end
k = ARGV.empty? ? A : B
p capture(k).owner
