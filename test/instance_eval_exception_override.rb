# An instance_eval of a builtin exception class runs for the exceptions of that class.
class RuntimeError
  def instance_eval(*) = (yield 1)
end
class StandardError
  def instance_eval(*) = (yield 2)
end
p RuntimeError.new("x").instance_eval { |v| v }
p TypeError.new("x").instance_eval { |v| v }
p Exception.new("x").instance_eval { |v| [v, self] }
begin
  raise ARGV.empty? ? "a" : TypeError
rescue => e
  p e.instance_eval { |v| v }
end
[RuntimeError.new("x"), TypeError.new("x"), 3].each { |e| p e.instance_eval { |v| v } }
