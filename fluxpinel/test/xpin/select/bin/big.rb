# A program that spinel refuses with its own Integer, and compiles with the
# Integer of the interpreter (--int-overflow promote). The refusal names
# the nil that goes into the Integer of an exception
# (test/reject/exception_ivar_set_nil_numeric_slot.rb of spinel). The
# program has no place for the interpreter.
class Counted < StandardError
  def initialize(message = "counted")
    super
    @count = 1
  end
end

counted = Counted.new
begin
  raise counted
rescue => e
  p e.instance_variable_set(:@count, nil)
end
