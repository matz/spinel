# A yielding method inlined at a call in an instance_eval block runs with
# its own receiver as self: its bare calls and @vars are the receiver's.
class Src
  def initialize(s) = @s = s
  def helper(n) = "src #{@s} #{n}"
  def walk
    return helper(0) unless block_given?
    yield helper(1)
    @s
  end
  def self.tag = "Src"
  def self.each_tag
    return tag unless block_given?
    yield tag
  end
end
class Other < Src
  def helper(n) = "other #{@s} #{n}"
end
class Alone
  def initialize(s) = @s = s
  def only(n) = "alone #{@s} #{n}"
  def walk
    return only(0) unless block_given?
    yield only(1)
    self
  end
end

class Host
  attr_accessor :source
  def initialize = @s = :host
  def name = "host #{@s}"
end

host = Host.new
srcs = [Src.new("a"), Other.new("b"), Alone.new("c")]
host.instance_eval do
  srcs.each { |x| x.walk { |v| p [name, v] } }
  l = lambda { |x| x.walk { |v| p [name, @s, v] }; name }
  srcs.each { |x| p l.call(x) }
  Src.each_tag { |t| p [t, name] }
  m = lambda { Src.each_tag { |t| p [t, @s] } }
  m.call
end
r = host.instance_exec(srcs) do |list|
  list.map do |x|
    got = nil
    (1..2).step(1) { |i| x.walk { |v| got = [i, v, name] } if i > 1 }
    got
  end
end
p r
pr = proc { |x| x.walk { |v| p [v, @s] }; self.name }
p host.instance_exec(srcs[2], &pr)
p host.instance_exec(srcs[0], &pr)
