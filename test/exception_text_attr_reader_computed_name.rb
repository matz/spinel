# Singleton methods with computed names beside an exception class with its
# own message reader.
class Registry
  SUFFIX = "cd"

  def self.add(name)
    define_singleton_method(name) { 1 }
  end
  add(:x)
  p x

  # (this one only has to compile: its effect is not tested here)
  def abcd = 1
  undef :"ab#{SUFFIX}"
end

class Failure < StandardError
  attr_reader :message

  def initialize(m) = @message = "failure #{m}"
end

begin
  raise Failure, "x"
rescue => e
  p e.message
end
