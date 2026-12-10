# spinel: int64
# Edge cases for Marshal.dump and Marshal.load across floats, strings,
# symbol links, bignums, and large containers.

# 1. Float byte-for-byte wire format and bit-exact round-trip
floats = [
  0.0, -0.0, Float::INFINITY, -Float::INFINITY, Float::NAN,
  Float::MIN, Float::MAX, Float::EPSILON,
  Math.ldexp(1.0, -1074), Math.ldexp(1.0, -1073), Math.ldexp(1.0, -1050),
  -Math.ldexp(1.0, -1074),
  1.0, -1.0, 2.0, 10.0, 12.0, 20.0, 100.0, 120.0, 123.0,
  1000.0, 1200.0, 1230.0, 1234.0, 10000.0, 12340.0, 100000.0,
  120000.0, 123000.0, 123400.0, 123450.0, 123456.0, 1234567.0,
  123456789012345.0, 1234567890123456.0, 1.234567890123456e16,
  12345678901234568.0, 1.2345678901234567e19,
  9007199254740991.0, 9007199254740992.0, 18014398509481984.0,
  1.0000000000000002,
  0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9,
  Math::PI, -Math::PI, Math::E,
  1e-10, 1e-9, 1e-8, 1e-7, 1e-6, 1e-5, 1e-4, 1e-3, 1e-2, 1e-1,
  1e5, 1e6, 1e10, 1e14, 1e15, 1e16, 1e17, 1e20, 1e25,
  1e-100, 1e100, 1e-308, 1e308, -1e308,
  9.999999999999999e-5, 9.999999999999998e-5, 9.0e-5,
  0.000123, 0.0000123, 0.00000123, 0.0001234567890123456,
  1.5, 10.5, 100.5, 1000.5, 10000.5, 100000.5, 1000000.5
]

floats.each_with_index do |f, i|
  d = Marshal.dump(f)
  rt = Marshal.load(d)
  ok = if f.nan?
         rt.nan?
       else
         [f].pack("G") == [rt].pack("G")
       end
  puts "f#{i}:#{d.unpack1("H*")}:#{ok}"
end

# 2. Loading padded / long (>64 byte) / special float payloads
def load_raw_float(raw)
  n = raw.bytesize
  hdr = if n == 0
          "\x00".b
        elsif n < 123
          (n + 5).chr.b
        elsif n < 256
          [1, n].pack("CC")
        elsif n < 65536
          [2, n & 0xff, (n >> 8) & 0xff].pack("CCC")
        else
          [3, n & 0xff, (n >> 8) & 0xff, (n >> 16) & 0xff].pack("CCCC")
        end
  Marshal.load("\x04\x08f".b + hdr + raw.b)
end

[
  "0", "-0", "inf", "-inf", "nan",
  "0" * 70 + "1.5",
  " " * 70 + "-2.25",
  "3.5" + "\0" * 70,
  "1e9999", "-1e9999", "1e-9999", "-1e-9999",
  "0." + "0" * 15000 + "1e15005"
].each_with_index do |raw, i|
  v = load_raw_float(raw)
  if v.nan?
    puts "rawf#{i}:nan"
  else
    puts "rawf#{i}:#{[v].pack("G").unpack1("H*")}"
  end
end

# 3. UTF-8, ASCII-8BIT, US-ASCII strings + :E symbol link ordering
str_cases = [
  ["hello", "world", :E, "again"],
  [:E, "hello", "world"],
  [:alpha, :E, "one", :beta, "two", :E],
  ["bin".b, "utf8", "bin2".b, "utf8_2", :E],
  ["caf\u00e9", "na\u00efve", "r\u00e9sum\u00e9"]
]
str_cases.each_with_index do |arr, i|
  d = Marshal.dump(arr)
  rt = Marshal.load(d)
  puts "str#{i}:#{d.unpack1("H*")}:#{rt == arr}"
end

# Verify encodings on round-trip
rt_enc = Marshal.load(Marshal.dump(["utf8", "raw".b]))
puts "enc:#{rt_enc[0].encoding.name},#{rt_enc[1].encoding.name}"
# US-ASCII wire record (:E => false) loads with matching text
us_ascii = Marshal.load("\x04\x08I\"\x08abc\x06:\x06EF".b)
puts "us_ascii:#{us_ascii == "abc"}"

# 4. Small and large positive/negative Bignums (stack and heap paths)
bignums = [
  2**63 - 1,
  -(2**63),
  2**63,
  -(2**63) - 1,
  2**64 - 1,
  2**64,
  -(2**64),
  2**256 - 1,
  2**256,
  -(2**256),
  2**500 + 12345,
  -(2**500 + 12345),
  2**512 - 1,
  2**1024,
  -(2**1024),
  2**1024 + 987654321
]
bignums.each_with_index do |bn, i|
  d = Marshal.dump(bn)
  rt = Marshal.load(d)
  puts "bn#{i}:#{d.unpack1("H*")}:#{rt == bn}"
end

# 5. Large Array and Hash round-trip (including Hash with default value)
big_arr = Array.new(500) { |i| i.even? ? i * 0.25 : "s#{i}" }
puts "big_arr:#{Marshal.load(Marshal.dump(big_arr)) == big_arr}"

big_hash = {}
300.times { |i| big_hash["k#{i}"] = i * 1.5 }
rt_hash = Marshal.load(Marshal.dump(big_hash))
puts "big_hash:#{rt_hash == big_hash}:#{rt_hash.size}"

def_hash = Hash.new(-1)
100.times { |i| def_hash[i] = "v#{i}" }
rt_def = Marshal.load(Marshal.dump(def_hash))
puts "def_hash:#{rt_def == def_hash}:#{rt_def[:missing]}"

# 6. Malformed oversized Array / Hash header raises cleanly without OOM
begin
  Marshal.load("\x04\x08[\x04\xff\xff\xff\x0f".b)
  puts "bad_arr:no_raise"
rescue ArgumentError
  puts "bad_arr:raised"
end

begin
  Marshal.load("\x04\x08{\x04\xff\xff\xff\x0f".b)
  puts "bad_hash:no_raise"
rescue ArgumentError
  puts "bad_hash:raised"
end
