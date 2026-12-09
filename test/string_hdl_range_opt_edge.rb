# frozen_string_literal: true

# 1. ASCII << loop querying .length, .[i], .ascii_only?, .valid_encoding?,
#    growing past inline buffer, then appending multi-byte UTF-8 and invalid UTF-8
s = +""
ok = true
300.times do |i|
  c = (65 + (i % 26)).chr
  s << c
  ok = false if s.length != i + 1
  ok = false if s[i] != c
  ok = false if s[0] != "A"
  ok = false unless s.ascii_only?
  ok = false unless s.valid_encoding?
end
puts "ascii_loop_ok=#{ok} len=#{s.length} bytes=#{s.bytesize}"

# Append 2-byte UTF-8 ("é") and 4-byte UTF-8 ("😀")
s << "é"
puts "after_e: len=#{s.length} bytes=#{s.bytesize} last=#{s[-1]} a7=#{s.ascii_only?} valid=#{s.valid_encoding?}"
s << "😀"
puts "after_emoji: len=#{s.length} bytes=#{s.bytesize} last=#{s[-1]} prev=#{s[-2]} a7=#{s.ascii_only?} valid=#{s.valid_encoding?}"

# Append ASCII after non-ASCII: must NOT falsely become ASCII7
s << "Z"
puts "after_Z: len=#{s.length} bytes=#{s.bytesize} last=#{s[-1]} a7=#{s.ascii_only?} valid=#{s.valid_encoding?}"

# Append invalid UTF-8 to a fresh ASCII string (after measuring to populate lcache/ASCII7)
inv = +"hello"
puts "inv_before: len=#{inv.length} a7=#{inv.ascii_only?} valid=#{inv.valid_encoding?}"
inv << "\xFF".dup.force_encoding("UTF-8")
puts "inv_after: len=#{inv.length} bytes=#{inv.bytesize} a7=#{inv.ascii_only?} valid=#{inv.valid_encoding?}"

# 2. UTF-8 ASCII appended to BINARY ("".b << "abc"), growing past inline cap
b = "".b
50.times { b << "HTTP/1.1 200 OK\r\n" }
puts "bin_ascii: enc=#{b.encoding.name} len=#{b.length} bytes=#{b.bytesize} a7=#{b.ascii_only?} valid=#{b.valid_encoding?}"

# 3. Non-ASCII UTF-8 appended to BINARY ASCII-only -> switches to UTF-8
b2 = "abc".b
b2 << "é"
puts "bin_to_utf8: enc=#{b2.encoding.name} len=#{b2.length} bytes=#{b2.bytesize} last=#{b2[-1]} a7=#{b2.ascii_only?} valid=#{b2.valid_encoding?}"

# 4. Non-ASCII BINARY appended to UTF-8 ASCII-only -> switches to BINARY
u2 = +"abc"
u2 << "\xFF".b
puts "utf8_to_bin: enc=#{u2.encoding.name} len=#{u2.length} bytes=#{u2.bytesize} a7=#{u2.ascii_only?} valid=#{u2.valid_encoding?}"

# 5. Incompatible encoding appends must raise Encoding::CompatibilityError without mutating
b3 = "\xFF".b
begin
  b3 << "é"
  puts "err5_missed"
rescue Encoding::CompatibilityError
  puts "err5_ok: enc=#{b3.encoding.name} bytes=#{b3.bytesize}"
end

u3 = +"é"
begin
  u3 << "\xFF".b
  puts "err6_missed"
rescue Encoding::CompatibilityError
  puts "err6_ok: enc=#{u3.encoding.name} bytes=#{u3.bytesize} val=#{u3}"
end

# 6. s.concat(a, b, c) & empty & self-aliasing (small <= 512 and large > 512)
c1 = +"start"
c1.concat(":", "alpha", ":", "beta")
puts "c1: val=#{c1} len=#{c1.length} a7=#{c1.ascii_only?} valid=#{c1.valid_encoding?}"
c1.concat("", "", "")
puts "c1_empty: val=#{c1} len=#{c1.length} a7=#{c1.ascii_only?}"
c1.concat("é")
puts "c1_utf8: val=#{c1} len=#{c1.length} bytes=#{c1.bytesize} a7=#{c1.ascii_only?} valid=#{c1.valid_encoding?}"

cs = +"ab"
cs.concat(cs, cs)
puts "cs_small: val=#{cs} len=#{cs.length} a7=#{cs.ascii_only?}"

cs2 = +"xy"
cs2.concat("[", cs2, "]", cs2)
puts "cs_mixed: val=#{cs2} len=#{cs2.length} a7=#{cs2.ascii_only?}"

cl = +("0123456789" * 60) # 600 bytes (> 512B stack buffer)
cl.concat(cl, cl)
puts "cl_large: len=#{cl.length} bytes=#{cl.bytesize} eq=#{cl == '0123456789' * 180} a7=#{cl.ascii_only?}"

# Self-alias with encoding switch
ce = +"abc"
ce.concat("\xFF".b, ce)
puts "ce_self_bin: enc=#{ce.encoding.name} bytes=#{ce.bytesize} a7=#{ce.ascii_only?}"

# BINARY ASCII receiver switching to UTF-8 via concat
cb = "abc".b
cb.concat("def", "é")
puts "cb_bin_to_utf8: enc=#{cb.encoding.name} val=#{cb} len=#{cb.length} a7=#{cb.ascii_only?}"

# 7. Atomic Encoding::CompatibilityError in concat (must NOT mutate receiver)
a1 = "\xFF".b
begin
  a1.concat("ok", "é")
  puts "a1_missed"
rescue Encoding::CompatibilityError
  puts "a1_ok: enc=#{a1.encoding.name} bytes=#{a1.bytesize}"
end

a2 = +"é"
begin
  a2.concat("ok", "\xFF".b)
  puts "a2_missed"
rescue Encoding::CompatibilityError
  puts "a2_ok: enc=#{a2.encoding.name} val=#{a2}"
end

a3 = +"abc"
begin
  a3.concat("é", "\xFF".b)
  puts "a3_missed"
rescue Encoding::CompatibilityError
  puts "a3_ok: enc=#{a3.encoding.name} val=#{a3} a7=#{a3.ascii_only?}"
end

a4 = +"abc"
begin
  a4.concat("\xFF".b, "é")
  puts "a4_missed"
rescue Encoding::CompatibilityError
  puts "a4_ok: enc=#{a4.encoding.name} val=#{a4} a7=#{a4.ascii_only?}"
end

# 8. Frozen string concat / << raising FrozenError
["", "abc"].each do |fz|
  begin
    fz << "x"
    puts "fz_shl_missed"
  rescue FrozenError
    puts "fz_shl_ok:#{fz.bytesize}"
  end
  begin
    fz << ""
    puts "fz_shl_empty_missed"
  rescue FrozenError
    puts "fz_shl_empty_ok:#{fz.bytesize}"
  end
  begin
    fz.concat("x", "y")
    puts "fz_concat_missed"
  rescue FrozenError
    puts "fz_concat_ok:#{fz.bytesize}"
  end
  begin
    fz.concat
    puts "fz_concat0_missed"
  rescue FrozenError
    puts "fz_concat0_ok:#{fz.bytesize}"
  end
end

# 9. Interpolated append preserves ASCII7 then clears on non-ASCII
ip = +""
10.times { |i| ip << "k#{i}," }
puts "ip_ascii: len=#{ip.length} a7=#{ip.ascii_only?} valid=#{ip.valid_encoding?}"
ip << "é#{1}"
puts "ip_utf8: len=#{ip.length} bytes=#{ip.bytesize} a7=#{ip.ascii_only?} valid=#{ip.valid_encoding?}"

# 10. Interior-pointer gsub adversarial test (byte 0xfd preceded by '@' at sp_str_hdr.size MSB offset)
adv1 = ("a" * 10 + "\x01\x01\x01@" + "b" * 12 + "\xfd\xc3\xa9").b
res1 = adv1.gsub("\xfd".b) { "X" }
res1.force_encoding("UTF-8")
puts "adv1: len=#{res1.length} bytes=#{res1.bytesize} last=#{res1[-1]} a7=#{res1.ascii_only?} valid=#{res1.valid_encoding?}"

adv2 = ("a" * 10 + "\x01\x01\x01@" + "b" * 12 + "\xfd\xff").b
res2 = adv2.gsub("\xfd".b) { "X" }
res2.force_encoding("UTF-8")
puts "adv2: len=#{res2.length} bytes=#{res2.bytesize} a7=#{res2.ascii_only?} valid=#{res2.valid_encoding?}"

# 10b. Empty BINARY gsub/sub results must preserve ASCII-8BIT encoding
g1 = "a".b.gsub("a") { "" }
g2 = "a".b.sub("a") { "" }
g3 = "".b.gsub("x") { "y" }
g4 = "a".b.gsub("a").each { "" }
g5 = "a".b.gsub("a").with_index { |_m, _i| "" }
puts "bin_empty_gsub: #{g1.encoding.name},#{g2.encoding.name},#{g3.encoding.name},#{g4.encoding.name},#{g5.encoding.name} lens=#{g1.length},#{g2.length},#{g3.length},#{g4.length},#{g5.length}"

# 11. force_encoding round-trip
fe = +"hello"
fe.force_encoding("BINARY")
puts "fe_bin: enc=#{fe.encoding.name} len=#{fe.length} a7=#{fe.ascii_only?} valid=#{fe.valid_encoding?}"
fe.force_encoding("UTF-8")
puts "fe_utf8: enc=#{fe.encoding.name} len=#{fe.length} a7=#{fe.ascii_only?} valid=#{fe.valid_encoding?}"
fe << "é"
fe.force_encoding("BINARY")
puts "fe_nonascii_bin: enc=#{fe.encoding.name} len=#{fe.length} a7=#{fe.ascii_only?} valid=#{fe.valid_encoding?}"
fe.force_encoding("UTF-8")
puts "fe_nonascii_utf8: enc=#{fe.encoding.name} len=#{fe.length} a7=#{fe.ascii_only?} valid=#{fe.valid_encoding?}"

# 12. String subclass (sp_String_init_embedded)
class MySubStr < String
end
ms = MySubStr.new
ms << "abc"
puts "sub_ascii: len=#{ms.length} a7=#{ms.ascii_only?} valid=#{ms.valid_encoding?}"
ms << "é"
puts "sub_utf8: len=#{ms.length} bytes=#{ms.bytesize} a7=#{ms.ascii_only?} valid=#{ms.valid_encoding?}"

# 13. Range#first(n) and zip with ranges (sp_range_first_n / sp_range_to_ia_first)
p (1..1000).first(0)
p (1..1000).first(1)
p (1..1000).first(10)
r500 = (1..1000).first(500)
puts "r500: len=#{r500.length} first=#{r500.first} last=#{r500.last}"
r2000 = (1..1000).first(2000)
puts "r2000: len=#{r2000.length} first=#{r2000.first} last=#{r2000.last}"
p (-10..10).first(5)
p (1...5).first(10)
p (1...1).first(5)
p (5..1).first(5)
p (10..).first(5)
p [1, 2, 3].zip(10..)
p [1, 2, 3, 4, 5].zip(1..3)
p [1, 2, 3].zip(1...3)
p [1, 2, 3].zip(5..1)
