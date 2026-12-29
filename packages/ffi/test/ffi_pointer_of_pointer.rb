# A pointer view keeps the source buffer alive and inherits its byte size.
require "ffi"

memory = FFI::MemoryPointer.new(:char, 16)
typed = FFI::Pointer.new(:int, memory)
plain = FFI::Pointer.new(memory)
p [typed.type_size, typed.size, typed.address == memory.address]
p [plain.type_size, plain.size, plain.address == memory.address]
p (typed + 4).size, FFI::Pointer.new(typed.slice(4, 8)).size
p FFI::Pointer.new(:int, 4096).size == FFI::Pointer.new(4096).size

def view(i)
  memory = FFI::MemoryPointer.new(:int64)
  memory.put_int64(0, i)
  FFI::Pointer.new(:int64, memory)
end

views = (0...200).map { |i| view(i) }
GC.start
p views.each_with_index.all? { |v, i| v.get_int64(0) == i }
