require "json"

# A captured builtin accepts a block but never yields to it, with or
# without the optional state argument.
json = Integer.instance_method(:to_json)
bound = json.bind(17)
p bound.call
p bound.call { raise "unexpected yield" }
p bound.call(nil) { raise "unexpected yield" }
p json.bind_call(23) { raise "unexpected yield" }
begin
  bound.call(&42)
rescue TypeError
  p :converted
end

class Writer
  def to_json = yield
end
p Writer.instance_method(:to_json).bind(Writer.new).call { :custom }
