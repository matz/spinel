# Comprehensive edge tests for optimized String#inspect, String#dump,
# Array#inspect, Hash#inspect, and IO::Buffer#hexdump / #inspect.

def redact_addr(s)
  s.gsub(/0x[0-9a-f]{16}/, "0xADDR")
end

puts "== String#inspect & String#dump =="
# Plain ASCII (empty, short, long > 1024)
["", "hello", "plain #a # trailing#", "A" * 1500].each do |s|
  puts "plain inspect len=#{s.bytesize}: #{s.inspect.bytesize} ok=#{s.inspect == '"' + s + '"'}"
  puts "plain dump len=#{s.bytesize}: #{s.dump.bytesize} ok=#{s.dump == '"' + s + '"'}"
end

# Quotes, backslashes, interpolation triggers, non-triggers
['"', '\\', '#{x}', '#$g', '#@i', '#@@c', '#a', '#', '#{', '#$', '#@', 'a"b\\c#{d}'].each do |s|
  puts "esc inspect: #{s.inspect}"
  puts "esc dump: #{s.dump}"
end

# Embedded NULs & all control bytes 0x00..0x1F and 0x7F
ctrl_utf8 = (0..31).map { |i| i.chr("UTF-8") }.join + "\x7F"
ctrl_bin = ctrl_utf8.b
puts "ctrl utf8 inspect: #{ctrl_utf8.inspect}"
puts "ctrl utf8 dump: #{ctrl_utf8.dump}"
puts "ctrl bin inspect: #{ctrl_bin.inspect}"
puts "ctrl bin dump: #{ctrl_bin.dump}"
puts "nul+digit inspect: #{("\0" + "1").inspect}"
puts "nul+digit dump: #{("\0" + "1").dump}"
puts "mid nul inspect: #{"a\0b\0c".inspect}"
puts "mid nul dump: #{"a\0b\0c".dump}"

# UTF-8 printable & unprintable (Cc, Zl, Zp, Cn, supplementary)
[
  "café",
  "日本語",
  "\u{1F600}",
  "\u0080\u0085\u009F",
  "\u2028\u2029",
  "\u0378",
  "\u{E0080}",
  "a\u2028b\u{1F600}c"
].each do |s|
  puts "u8 inspect: #{s.inspect}"
  puts "u8 dump: #{s.dump}"
end

# Invalid UTF-8 sequences (lone cont, truncated, overlong, surrogate, >U+10FFFF)
[
  "a\x80b",
  "\xC3",
  "\xC0\xAF",
  "\xED\xA0\x80",
  "\xED\xB0\x80",
  "\xF4\x90\x80\x80",
  "\xFF\xFE"
].each do |s|
  puts "badu8 inspect: #{s.inspect}"
  puts "badu8 dump: #{s.dump}"
end

# BINARY strings: plain ASCII and high bytes, encoding preservation on dump
b_ascii = "hello".b
b_high = "ab\x00\x7f\x80\xc3\xa9\xff".b
puts "bin ascii inspect: #{b_ascii.inspect} enc=#{b_ascii.inspect.encoding}"
puts "bin ascii dump: #{b_ascii.dump} enc=#{b_ascii.dump.encoding}"
puts "bin high inspect: #{b_high.inspect}"
puts "bin high dump: #{b_high.dump} enc=#{b_high.dump.encoding}"

# Long (> 1024B) escaped / UTF-8 / binary strings (spills stack buffer)
long_esc = ("a\n\t\"\\#\x01\u2028é" * 120)
long_bin = ("\x00\x01\x80\xff" * 350).b
puts "long_esc inspect len=#{long_esc.inspect.bytesize} prefix=#{long_esc.inspect[0, 40]}"
puts "long_esc dump len=#{long_esc.dump.bytesize} prefix=#{long_esc.dump[0, 40]}"
puts "long_bin inspect len=#{long_bin.inspect.bytesize} prefix=#{long_bin.inspect[0, 40]}"
puts "long_bin dump len=#{long_bin.dump.bytesize} prefix=#{long_bin.dump[0, 40]}"

# Symbol#inspect
[
  :"a\x00", :"a\x00b", :foo, :foo?, :foo!, :foo=, :@a, :@@a, :$a,
  :+, :[], :[]=, :<=>, :"a b", :café, :"é\x00", :""
].each do |sym|
  puts "sym: #{sym.inspect}"
end

puts "== Array#inspect & Hash#inspect =="
# Empty containers & mutability of returned string
ea = [].inspect
ea << "x"
eh = {}.inspect
eh << "y"
puts "empty mut: #{ea} #{eh} #{[].inspect} #{{}.inspect}"

# Mixed scalars & symbols
arr_mix = [0, 1, -1, 42, -999999999, true, false, nil, :foo, :foo?, :foo!, :foo=, :@a, :@@a, :$a, :+, :"a b", :"a\0b", :café, "str\n\"", 1.5]
puts "arr_mix: #{arr_mix.inspect}"

h_keys = {}
[:foo, :foo?, :foo!, :foo=, :@a, :@@a, :$a, :+, :[], :"a b", :"a\0b", :café, :"9a", :""].each_with_index do |k, idx|
  h_keys[k] = idx
end
puts "h_sym_keys: #{h_keys.inspect}"

h_non_sym = { 1 => :one, "two" => 2, true => false, nil => nil, [3] => { a: 4 } }
puts "h_non_sym: #{h_non_sym.inspect}"

# Nested sibling vs cyclic containers
sub = [1, 2]
puts "sibling: #{[sub, sub].inspect}"
cyc_a = [1]
cyc_a << cyc_a
puts "cyc_a: #{cyc_a.inspect}"
cyc_h = { a: 1 }
cyc_h[:self] = cyc_h
puts "cyc_h: #{cyc_h.inspect}"

# Custom #inspect raising mid-inspect (unwind safety & recursion stack cleanup)
class BoomInspect
  def initialize(boom)
    @boom = boom
  end
  def inspect
    raise "inspect boom" if @boom
    "OK"
  end
end

boom_arr = [1, :a, BoomInspect.new(true), 2]
begin
  boom_arr.inspect
rescue RuntimeError => e
  puts "caught arr boom: #{e.message}"
end
# Container inspect still works cleanly afterward (no leaked recur frame)
puts "after arr boom: #{[1, BoomInspect.new(false), :ok].inspect}"

boom_hash = { a: 1, b: BoomInspect.new(true), c: 2 }
begin
  boom_hash.inspect
rescue RuntimeError => e
  puts "caught hash boom: #{e.message}"
end
puts "after hash boom: #{{ a: BoomInspect.new(false), b: 2 }.inspect}"

# Large (> 512 byte) arrays and hashes (spills sb[256] -> gbuf multiple times)
big_arr = []
150.times { |i| big_arr << (i.even? ? i * 13 - 100 : :"item_#{i}") }
ba_s = big_arr.inspect
puts "big_arr len=#{ba_s.bytesize} head=#{ba_s[0, 50]} tail=#{ba_s[-30, 30]}"

big_hash = {}
100.times { |i| big_hash[:"k_#{i}"] = i * 7 }
bh_s = big_hash.inspect
puts "big_hash len=#{bh_s.bytesize} head=#{bh_s[0, 50]} tail=#{bh_s[-30, 30]}"

puts "== IO::Buffer#hexdump & #inspect =="
# Empty & null buffers
b0 = IO::Buffer.new(0)
puts "b0 hexdump: #{b0.hexdump.inspect}"
puts "b0 inspect: #{redact_addr(b0.inspect)}"

bf_empty = IO::Buffer.for("")
puts "for('') hexdump: #{bf_empty.hexdump.inspect}"
puts "for('') inspect: #{redact_addr(bf_empty.inspect)}"

# Freed buffer
bf_freed = IO::Buffer.new(16)
bf_freed.free
puts "freed hexdump: #{bf_freed.hexdump.inspect}"
puts "freed inspect: #{redact_addr(bf_freed.inspect)}"

# Partial last line, exact multiple, custom width / offset / len
b20 = IO::Buffer.new(20)
b20.set_string("0123456789ABCDEF\x00\x1f\x7f\xff")
puts "b20 default:\n#{b20.hexdump}"
puts "b20 w=4:\n#{b20.hexdump(0, 20, 4)}"
puts "b20 w=7 off=3 len=10:\n#{b20.hexdump(3, 10, 7)}"
puts "b20 len=0: #{b20.hexdump(4, 0, 16).inspect}"
puts "b20 tail default: #{b20.hexdump(18)}"
puts "b20 tail explicit: #{b20.hexdump(18, 2, 8)}"
puts "b20 inspect:\n#{redact_addr(b20.inspect)}"

# All 256 byte values 0x00..0xFF
b256 = IO::Buffer.new(256)
i = 0
while i < 256
  b256.set_value(:U8, i, i)
  i += 1
end
hd256 = b256.hexdump
puts "b256 hexdump len=#{hd256.bytesize}"
puts hd256
puts "b256 inspect:\n#{redact_addr(b256.inspect)}"

# > 256 bytes buffer inspect truncation
b300 = IO::Buffer.new(300)
b300.set_string("A" * 300)
insp300 = redact_addr(b300.inspect)
puts "b300 inspect lines=#{insp300.lines.size} last=#{insp300.lines.last.chomp}"
