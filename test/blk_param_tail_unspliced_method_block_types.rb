# A method whose tail calls its &block (or hands it to instance_exec) and
# that calls itself, so no call splices it: each call answers what its own
# block answers, blocks of different types at different calls.
class Rel
  def initialize(n) = @n = n

  def run_self(&block)
    run_self() if ARGV.size > 99
    self.instance_exec(&block)
  end

  def run_c(&block)
    run_c() if ARGV.size > 99
    block.call
  end

  def run_ret(&block)
    return 0 if ARGV.size > 99
    block.call(@n)
  end
end
r = Rel.new(10)
p r.run_self { @n + 1 }
p r.run_self { "s#{@n}" }
p r.run_c { 11 }
p r.run_c { "s" }
p r.run_ret { |n| n * 2 }
p r.run_ret { |n| [n] }
