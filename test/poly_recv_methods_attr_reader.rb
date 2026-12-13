# A program class's own reader named `methods` answers the call on a
# receiver whose class only the run time knows, beside Object#methods.
class Definition
  attr_reader :methods
  def initialize
    @methods = {a: "ok"}
  end
end

def lookup(d, key)
  d&.methods&.[](key)
end

def count(d)
  d.methods.size > 0
end

d = [Definition.new, 2, "abc", true, nil][ARGV.size]
p lookup(d, :a)
p lookup(nil, :a)
p d.methods
p count(d)
p count([2, Definition.new][ARGV.size + 1])
