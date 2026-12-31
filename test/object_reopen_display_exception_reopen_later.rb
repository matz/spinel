# Exception#to_s and #inspect reopened after the exceptions are shown:
# the earlier calls use the builtin methods.
class Object
  def to_s = "loud"
  def inspect = "LOUD"
end
class E < StandardError; end
p E.new("m")
puts E.new("m")
puts "#{E.new('i')}"
class Exception
  def to_s = "exc"
  def inspect = "EXC"
end
