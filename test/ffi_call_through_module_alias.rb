# spinel: not-cruby (ffi_func and ffi_buffer are Spinel extensions)
# A constant that holds an FFI module reaches the module's bindings, as it
# reaches a plain module's methods: `D = C; D.strlen(p)`. The binding was
# found by the name written, so the call raised NoMethodError, or answered
# nil without a word where the result was not used as a receiver. (ffi_* is a
# spinel extension, so the expected output is authored.)
module C
  ffi_func :strdup, [:str], :ptr
  ffi_func :strlen, [:ptr], :size_t
  ffi_func :abs, [:int], :int
end

module Outer
  module CMath
    ffi_lib "m"
    ffi_func :fabs, [:double], :double
  end
end

module Buf
  ffi_buffer :scratch, 16
  ffi_read_u32 :u32, 0
end

module Plain
  def self.abs(n) = "plain #{n}"
end

D = C
E = D
M = Outer::CMath
B = Buf
P = Plain

def aliased(text)
  q = D.strdup(text)
  puts q.nil? ? "NULL" : D.strlen(q)
end

aliased("abcde")
puts E.abs(-3) + 1
puts M.fabs(-1.5)
puts B.u32(B.scratch)
puts P.abs(-3)

# An alias inside another module, read there and by its path.
module App
  Lib = Outer::CMath
  def self.size(x) = Lib.fabs(x)
end
puts App.size(-2.5)
puts App::Lib.fabs(-3.5)

# A name the module does not bind is still missing.
begin
  D.missing(1)
rescue NoMethodError => e
  puts e.message
end

# An alias read before its assignment runs, or whose assignment never does.
def early = Late.abs(-1)
begin
  puts early
rescue NameError => e
  puts e.message
end
Late = C
puts early
Never = C if ARGV.size > 5
begin
  puts Never.abs(-2)
rescue NameError => e
  puts e.message
end
