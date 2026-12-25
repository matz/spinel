# A method's own block handed on to instance_eval or instance_exec of a
# value known only at run time, the method called from a kept proc's
# body: the block runs with the value as self.
def id(v) = v
id("emi") if ARGV.size > 99
class Names
  def initialize(n = 1) = (@n = n)
  def created_at = :column
  def n2 = @n * 2
end
class Sub < Names; end
class Query
  def initialize(label) = (@label = label)
  def where(&block) = id(Names.new(3)).instance_eval(&block)
  def wx(v, &block) = id(v).instance_exec(5, &block)
end
def keep(&block) = block
body = keep { where { created_at } }
p Query.new("q").instance_exec(&body)
p Query.new("q").instance_exec(&keep { where { [created_at, n2] } })
p Query.new("q").instance_exec(&keep { wx(Sub.new(4)) { |a| n2 + a } })
