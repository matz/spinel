# Threads that each make memory of growing sizes: the zeros a new MemoryPointer
# and the frame of a call are copied from were one buffer for all the threads,
# and two that grew it at once freed the same block.
require "ffi"

r = 8.times.map do |i|
  Thread.new do
    bad = 0
    1.upto(400) do |k|
      m = FFI::MemoryPointer.new(:char, k * 64)
      bad += 1 if m.size != k * 64 || m.get_bytes(0, k * 64) != "\0" * (k * 64)
      m.put_int64(k * 64 - 8, i)
      bad += 1 if m.get_int64(k * 64 - 8) != i
    end
    bad
  end
end
p r.map(&:value)
