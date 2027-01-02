# Claiming to respond does not provide a dig method on an Integer.
class Integer
  def respond_to?(name, *)
    name == :dig || super
  end
end
record = Struct.new(:left).new(7)
begin
  record.dig(:left, :key)
rescue TypeError => error
  p error.message
end

class Integer
  def dig(*path) = path
end
p record.dig(:left, :key)
