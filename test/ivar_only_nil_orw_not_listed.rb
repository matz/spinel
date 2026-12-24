class Nd
  def cached; @cached ||= nil; end
end
n = Nd.new
n.cached
p n.instance_variables
puts n.inspect.sub(/0x\h+/, "X")
p n.instance_variable_defined?(:@cached)
