# Threads that each make callbacks at the same moment: the closures were
# numbered by an unguarded read and append of one Array, so two could get one
# number, or a callback found nothing under its own.
require "ffi"

module C
  extend FFI::Library
  ffi_lib FFI::Library::LIBC
  callback :cmp, [:pointer, :pointer], :int
  attach_function :bsearch, [:pointer, :pointer, :size_t, :size_t, :cmp], :pointer
  attach_function :snprintf, [:pointer, :size_t, :string, :varargs], :int
end

one = FFI::MemoryPointer.new(:int, 1)
r = 8.times.map do |i|
  Thread.new do
    bad = 0
    300.times do |k|
      seen = nil
      C.bsearch(one, one, 1, 4) { |a, b| seen = [i, k]; 0 }
      bad += 1 if seen != [i, k]
      f = FFI::Function.new(:int, [:int]) { |x| x + k }
      bad += 1 if f.call(i) != i + k
    end
    buf = FFI::MemoryPointer.new(:char, 32)
    C.snprintf(buf, 32, "%d-%d", :int, i, :int, 7)
    bad += 1 if buf.read_string != "#{i}-7"
    bad
  end
end
p r.map(&:value)
