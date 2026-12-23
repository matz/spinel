# spinel: not-cruby -- ffi_source and ffi_func are native Spinel declarations.
# FFI arguments in a branch the types rule out.
#
# Every call passes bind a String, so the `when Blob` arm is dead and its
# `value.bytes` is String#bytes, an Array: Array has no bytesize, so that
# argument lowers to the NoMethodError raise, and the Array itself is no C
# string. Each must still be well-typed C: a dead zero after the raise for
# the :long, a TypeError for the :binstr (as the ffi gem raises).
module Native
  ffi_source <<~'C'
    long native_take(const char *s, long len) { (void)s; return len; }
  C
  ffi_func :native_take, [:binstr, :long], :long
end

class Blob
  attr_reader :bytes

  def initialize(bytes)
    @bytes = bytes.b
  end
end

def bind(value)
  case value
  when Blob
    bytes = value.bytes
    Native.native_take(bytes, bytes.bytesize)
  else
    s = value.to_s
    Native.native_take(s, s.bytesize)
  end
end

puts bind("hello")
puts Blob.new("abc").bytes

begin
  Native.native_take([1], 1)
rescue TypeError
  puts "invalid string"
end
