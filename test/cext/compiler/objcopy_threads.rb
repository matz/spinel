require_relative "objcopy"
# a copy hook waits for a thread that calls the extension
class Waits
  attr_reader :got
  def initialize_copy(other)
    @got = Thread.new { ObjCopy.duplicate([1, 2]) }.value
    raise ArgumentError, "after" if $raise
  end
end
p ObjCopy.duplicate(Waits.new).got, ObjCopy.copy(Waits.new).got
$raise = true
begin
  ObjCopy.copy(Waits.new)
rescue ArgumentError => e
  p e.message
end
$raise = false
p 4.times.map { Thread.new { ObjCopy.duplicate(Waits.new).got.sum } }.sum(&:value)
