# An instance reader named proc in another class does not change what
# proc { } runs in a class body, so the word applies.
class Job
  attr_reader :proc
  def initialize(pr) = @proc = pr
end
p Job.new(1).proc
class B
  proc { private }[]
  def g = 1
end
p B.public_method_defined?(:g)
