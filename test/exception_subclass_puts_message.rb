# puts of an exception subclass instance prints its message, as
# Exception#to_s gives it.
class Err < StandardError; end
class Deep < Err; end
class Named < StandardError
  def initialize(msg = "named default") = super
end
puts Err.new("m")
puts Deep.new("d")
puts Named.new
puts Err.new
e = Deep.new("kept")
puts e
