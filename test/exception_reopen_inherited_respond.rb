class StandardError; def zz = 1; end
class E < StandardError; end
p E.new("m").respond_to?(:message)
p E.new("m").respond_to?(:backtrace)
class Child < E; end
e = Child.new("deep")
p e.respond_to?(:cause), e.respond_to?("message"), e.respond_to?(:zz)
p e.respond_to?(:initialize), e.respond_to?(:initialize, true)
p e.respond_to?(:missing_name), e.respond_to?(:key)
p e.message
