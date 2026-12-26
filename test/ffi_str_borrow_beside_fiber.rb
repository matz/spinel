# spinel: gc-stress
# spinel: not-cruby -- ffi_func and offload: are Spinel's own; the answers are libc's.
# A program that makes a fiber still hands a shared String's live buffer to a
# C function's :str argument instead of a copy: a fiber runs only where Ruby
# code resumes it, never inside the C call. The fiber below grows the String
# past its buffer between the calls, and reads it in its own body; each call
# answers for what the String holds then. An offloaded call, whose caller
# waits while other code may run, keeps the copy.
module LibC
  ffi_func :strlen, [:str], :int
  ffi_func :strncmp, [:str, :str, :int], :int
end

module Off
  ffi_source <<~C
    #include <string.h>
    long off_len(const char *s) { return (long)strlen(s); }
  C
  ffi_func :off_len, [:str], :long, offload: true
end

s = +"1"
t = s
grow = Fiber.new do
  3.times do |i|
    t << "0" * (100 * (i + 1))
    Fiber.yield [t.size, LibC.strlen(t)]
  end
  :done
end
4.times do
  p [LibC.strlen(s), Off.off_len(s), LibC.strncmp(s, t, s.size)]
  p grow.resume
end
