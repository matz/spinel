# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# spinel: not-cruby -- the spinel-native FFI DSL (ffi_buffer / ffi_read_* / ffi_write_*); the .expected is authored
# `ffi_read_f32` / `ffi_read_f64` read a float and a double out of a buffer,
# and `ffi_write_f32` / `ffi_write_f64` store one, as Floats. A C function
# that fills a double it is handed a pointer to (modf's integer part) is read
# back without reinterpreting the bits through an integer reader.
module M
  ffi_func :modf, [:double, :ptr], :double
  ffi_buffer :buf, 16
  ffi_buffer :ip, 8

  ffi_write_f64 :wd, 0
  ffi_read_f64  :rd, 0
  ffi_read_u64  :rd_bits, 0

  ffi_write_f32 :wf, 8
  ffi_read_f32  :rf, 8
  ffi_read_u32  :rf_bits, 8

  ffi_read_f64  :int_part, 0
end

puts M.wd(M.buf, 1.5)
puts M.rd(M.buf)
puts M.rd_bits(M.buf).to_s(16)
puts M.rd(M.buf).class

M.wd(M.buf, -0.1)
puts M.rd(M.buf)

# an Integer stores as a double
M.wd(M.buf, 3)
puts M.rd(M.buf)

puts M.wf(M.buf, 1.5)
puts M.rf(M.buf)
puts M.rf_bits(M.buf).to_s(16)

# a float holds 0.1 to 24 bits: the read gives back that value, widened
M.wf(M.buf, 0.1)
puts M.rf(M.buf)

# modf returns the fraction and writes the integer part through the pointer
puts M.modf(3.75, M.ip)
puts M.int_part(M.ip)
