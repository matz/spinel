# An override that has no use for its block: the block of a call on a value of another class runs as the builtin's does
class Integer
  def instance_eval(*a) = [:own, a.size]
end
class Host
  def initialize = @iv = :host
  def b(v) = v.instance_eval { [self.class, @iv] }
end
p Host.new.b("s")
p "s".instance_eval { size }
class Word < String
  def instance_exec(*a, &b) = [:word, a.size]
end
p Host.new.instance_exec(3) { |x| [x, @iv] }
