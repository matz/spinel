# spinel: int64
# A pointer's address is the machine word C takes: Pointer.new of an Integer
# or of another pointer keeps it an Integer, so a method declared to answer
# an Integer from it is not handed a box. Anything else is refused as the gem
# refuses it: an Integer past the word with RangeError, any other value with
# TypeError.
require "ffi"

module Addr
  #: (FFI::Pointer ptr, Integer off) -> Integer
  def self.at(ptr, off)
    ptr.address + off
  end
end

base = FFI::MemoryPointer.new(16)
p Addr.at(base, 8) - base.address
p FFI::Pointer.new(48).address
p FFI::Pointer.new(FFI::Pointer.new(32)).address
p FFI::Pointer.new(:int, 64).address
p FFI::Pointer.new(:int, FFI::Pointer.new(80)).address
p FFI::Pointer.new(base).address == base.address
p Addr.at(FFI::Pointer.new(1000), 24)

# The word is unsigned in the gem: an Integer in its upper half is the same
# address as its negative twin, here and once C has stored and handed it back.
span = FFI.find_type(:pointer).size == 8 ? 2**64 : 2**32
p FFI::Pointer.new(span - 1) == FFI::Pointer.new(-1)
p FFI::Pointer.new(span / 2) == FFI::Pointer.new(-span / 2)
cell = FFI::MemoryPointer.new(:pointer)
cell.put_pointer(0, FFI::Pointer.new(span - 16))
p cell.get_pointer(0) == FFI::Pointer.new(-16)
p FFI::Pointer.new(:int, span - 8) == FFI::Pointer.new(-8)

# The bound the package checks against is not a constant the gem has.
begin
  FFI::Pointer::WORD_MAX
  puts "WORD_MAX visible"
rescue NameError
  puts "NameError"
end
p defined?(FFI::Pointer::WORD_MAX)

[span, 2**70, 1.5, "x", nil, :s].each do |v|
  begin
    FFI::Pointer.new(v)
    puts "accepted"
  rescue RangeError => e
    puts "RangeError"
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end
