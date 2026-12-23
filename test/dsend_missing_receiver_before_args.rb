# A send by a run-time name whose receiver raises (a method its class does
# not have) raises there: the arguments never run
class EmiBox
  def initialize(v) = @v = v
end
def y(v) = yield(v)
class Target
end
def argument(fail)
  puts :argument
end
def probe(o, name, fail = false)
  EmiBox.new(o).v.public_send(y(name) { |v| v }, argument(fail))
rescue NoMethodError => e
  p e.name
end
probe(Target.new, :empty)
begin
  EmiBox.new(1).v.send(y(:a) { |v| v }, argument(1))
rescue NoMethodError => e
  p e.name
end
o = ARGV.size > 99 ? 1 : Target.new
begin
  o.send(y(:zz) { |v| v }, argument(1))
rescue NoMethodError => e
  p e.name
end
