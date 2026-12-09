# spinel: int64
# Edge cases for binary/octal/hex integer formatting, sprintf buffers and
# embedded NULs, string splices and boxed inserts, and File/IO line reading.
require "tmpdir"

# 1. %b / %B / %o / %x / %X formatting (including negative values and >128-byte precision)
vals = [0, 1, 255, 256, -1, -2, -7, -8, -15, -16, -255, -256, 9223372036854775807, -9223372036854775807 - 1]
specs = ["%b", "%B", "%o", "%x", "%X", "%#b", "%#o", "%#x", "%#X",
         "%08x", "%08b", "%08o", "%+x", "% x", "%+08x", "%-10x",
         "%.0x", "%.0o", "%#.0o", "%#.0x", "%#010x", "%#010b", "%#010o"]
vals.each do |v|
  out = specs.map { |sp| sp % v }
  puts "#{v}: #{out.join('|')}"
end

# Precision and width past the 128-byte fast path
[0, 42, -1, -255, -9223372036854775807 - 1].each do |v|
  s1 = "%.140x" % v
  s2 = "%#0150b" % v
  s3 = "%-.135o" % v
  puts "wide #{v}: #{s1.bytesize}:#{s1[0, 8]}..#{s1[-6, 6]} | #{s2.bytesize}:#{s2[0, 8]}..#{s2[-6, 6]} | #{s3.bytesize}:#{s3[0, 8]}..#{s3[-6, 6]}"
end

# Width/precision overflow on binary/octal/hex (Fixnum & Bignum, short & heap buf) + valid empty "%.0x" % 0
puts "empty_prec0: #{("%.0x" % 0).inspect}|#{("a%.0xb" % 0).inspect}|#{("a%#.0xb" % 0).inspect}|#{("a%#.0ob" % 0).inspect}"
[
  -> { "a%2147483648xb" % 1 },
  -> { "a%.2147483648xb" % 1 },
  -> { (("P" * 530) + "%2147483648x") % 1 },
  -> { (("P" * 530) + "%.2147483648x") % 1 },
  -> { "a%2147483648bb" % 1 },
  -> { "a%.2147483648ob" % -1 },
  -> { "a%2147483648xb" % (1 << 100) },
  -> { "a%.2147483648xb" % (1 << 100) }
].each do |fn|
  begin
    res = fn.call
    puts "no_overflow: #{res.inspect}"
  rescue => e
    puts "overflow: #{e.class}: #{e.message}"
  end
end

# 2. sprintf / % short (< 512 B) and long (> 512 B) formats, literal chunks, embedded NULs, errors
puts sprintf("short=%s num=%06d hex=%08x flt=%.2f pct=%% ch=%c", "ok", 42, 0xbeef, 3.25, 65)
puts sprintf("no_spec_short_literal_only")
long_lit = "L" * 600
puts (sprintf(long_lit) == long_lit)
long_fmt = ("A" * 505) + "%s" + ("B" * 40) + "%08x" + ("C" * 50)
long_res = sprintf(long_fmt, "MID", 0x1234)
puts "long_res: #{long_res.bytesize} #{long_res[503, 10]} #{long_res[-60, 14]}"

# Embedded NULs in short and long formats
nul_short = ("a\0b%d\0c%s\0" % [7, "z"])
puts "nul_short: #{nul_short.bytesize} #{nul_short.bytes.inspect}"
nul_long = (("x" * 520) + "\0%d\0%s\0") % [9, "end"]
puts "nul_long: #{nul_long.bytesize} #{nul_long[-10, 10].bytes.inspect}"

# Named refs and error paths on both short and long buffers
puts sprintf("%{a}-%<b>04x", a: "hi", b: 15)
puts sprintf(("P" * 530) + "%{a}-%<b>04x", a: "hi", b: 15).bytesize
[
  -> { sprintf("%{missing}", a: 1) },
  -> { sprintf(("P" * 530) + "%{missing}", a: 1) },
  -> { sprintf("%d %d", 1) },
  -> { sprintf(("P" * 530) + "%d %d", 1) },
  -> { sprintf("%q", 1) },
  -> { sprintf(("P" * 530) + "%q", 1) },
  -> { sprintf("%d", "not_int") },
  -> { sprintf(("P" * 530) + "%d", "not_int") },
  -> { sprintf("%f", "not_flt") },
  -> { sprintf(("P" * 530) + "%f", "not_flt") },
  -> { sprintf("%1$s %s", "a", "b") },
  -> { sprintf(("P" * 530) + "%1$s %s", "a", "b") }
].each do |fn|
  begin
    fn.call
    puts "no_error"
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end

# 3. String#[]= and boxed String#insert (ASCII, UTF-8, invalid UTF-8, NULs, binary/UTF-8)
def boxed_insert(s, idx, val)
  box = [s, 1]
  box[0].insert(idx, val)
  box[0]
end

puts boxed_insert(+"abcdef", 0, "XY")
puts boxed_insert(+"abcdef", 3, "XY")
puts boxed_insert(+"abcdef", 6, "XY")
puts boxed_insert(+"abcdef", -1, "XY")
puts boxed_insert(+"abcdef", -2, "XY")
puts boxed_insert(+"あいうえお", 0, "界")
puts boxed_insert(+"あいうえお", 2, "世界")
puts boxed_insert(+"あいうえお", 5, "末")
puts boxed_insert(+"あいうえお", -1, "端")
puts boxed_insert(+"あいうえお", -3, "中")

# Embedded NULs in splice and boxed insert
sn = +"a\0b\0c"
sn[1, 2] = "X\0Y"
puts "sn: #{sn.bytesize} #{sn.bytes.inspect}"
bi_nul = boxed_insert(+"a\0b", 2, "\0Z")
puts "bi_nul: #{bi_nul.bytesize} #{bi_nul.bytes.inspect}"

# Invalid UTF-8 bytes in UTF-8 string
inv = (+"\xff\xfea\xe3\x81\x82").force_encoding("UTF-8")
inv[1, 2] = "Z"
puts "inv: #{inv.bytesize} #{inv.bytes.inspect} enc=#{inv.encoding}"
inv2 = (+"\xffa\xe3\x81\x82").force_encoding("UTF-8")
inv2 = boxed_insert(inv2, 2, "Q")
puts "inv2: #{inv2.bytesize} #{inv2.bytes.inspect} enc=#{inv2.encoding}"

# Binary + UTF-8 combinations
b1 = +"abc".b
b1[1, 1] = "XY"
puts "b1: #{b1} enc=#{b1.encoding}"
u1 = +"abc"
u1[1, 1] = "XY".b
puts "u1: #{u1} enc=#{u1.encoding}"
b2 = +"abc".b
b2[1, 1] = "é"
puts "b2: #{b2.bytes.inspect} enc=#{b2.encoding}"
u2 = +"abc"
u2[1, 1] = "\xff".b
puts "u2: #{u2.bytes.inspect} enc=#{u2.encoding}"
puts "bi_ascii_bin: #{boxed_insert(+'abc', 1, 'XY'.b)}"
puts "bi_bin_ascii: #{boxed_insert(+'abc'.b, 1, 'XY')}"
begin
  boxed_insert(+"aé", 1, "\xff".b)
  puts "no_compat_err"
rescue => e
  puts "compat_err: #{e.class}: #{e.message}"
end
begin
  boxed_insert(+"éa", 1, "\xff".b)
  puts "no_compat_err2"
rescue => e
  puts "compat_err2: #{e.class}: #{e.message}"
end

# Out-of-range boxed insert
begin
  boxed_insert(+"abc", 10, "x")
  puts "no_idx_err"
rescue => e
  puts "idx_err: #{e.class}"
end

# 4. File#gets / readlines (default \n, custom sep, paragraph mode, empty lines, >256B, >64KB, NULs, pipes)
dir = Dir.tmpdir
p1 = File.join(dir, "sp_fmt_io_opt_1_#{Process.pid}.txt")
p2 = File.join(dir, "sp_fmt_io_opt_2_#{Process.pid}.txt")
p3 = File.join(dir, "sp_fmt_io_opt_3_#{Process.pid}.txt")
p4 = File.join(dir, "sp_fmt_io_opt_4_#{Process.pid}.txt")

begin
  # 4a. Default \n, empty lines, \r\n, NUL inside line, >64KB line followed by short line, no trailing \n
  giant = "G" * 70_000
  File.open(p1, "wb") do |f|
    f.write("first\n\nsecond\r\nwith\0nul\n#{giant}\nafter_giant\nlast_no_nl")
  end
  lines_raw = File.readlines(p1)
  puts "p1_raw: count=#{lines_raw.length} lens=#{lines_raw.map(&:bytesize).inspect}"
  puts "p1_raw_nul: #{lines_raw[3].bytes.inspect}"
  puts "p1_raw_last: #{lines_raw[6].inspect}"
  lines_chomp = File.readlines(p1, chomp: true)
  puts "p1_chomp: count=#{lines_chomp.length} lens=#{lines_chomp.map(&:bytesize).inspect}"
  puts "p1_chomp_vals: #{[lines_chomp[0], lines_chomp[1], lines_chomp[2], lines_chomp[5], lines_chomp[6]].inspect}"

  # 4b. Single-byte custom sep ("|", "\0") and multi-byte sep ("::") with lines > 256 B
  long_rec = "R" * 400
  File.open(p2, "wb") do |f|
    f.write("a|b\r||#{long_rec}|tail")
  end
  puts "p2_pipe: #{File.readlines(p2, '|').map(&:bytesize).inspect}"
  puts "p2_pipe_chomp: #{File.readlines(p2, '|', chomp: true).map { |s| s.bytesize > 10 ? "len=#{s.bytesize}" : s.inspect }.inspect}"

  File.open(p3, "wb") do |f|
    f.write("n1\0\0n2\0end")
  end
  puts "p3_nul: #{File.readlines(p3, "\0").map(&:bytes).inspect}"
  puts "p3_nul_chomp: #{File.readlines(p3, "\0", chomp: true).inspect}"

  # 4c. Paragraph mode "" and multi-byte sep "::" and limit splitting UTF-8
  File.open(p4, "wb") do |f|
    f.write("\n\npara1 line1\npara1 line2\n\n\npara2\n\n#{('P' * 300)}\n\n")
  end
  paras = File.readlines(p4, "")
  puts "p4_para: count=#{paras.length} lens=#{paras.map(&:bytesize).inspect}"
  paras_c = File.readlines(p4, "", chomp: true)
  puts "p4_para_chomp: #{[paras_c[0], paras_c[1], paras_c[2].bytesize].inspect}"

  File.open(p4, "wb") do |f|
    f.write("あいう::#{('X' * 300)}::end")
  end
  puts "p4_multi: #{File.readlines(p4, '::', chomp: true).map { |s| s.bytesize > 20 ? "len=#{s.bytesize}" : s }.inspect}"
  File.open(p4, "r") do |f|
    puts "p4_limit_utf8: #{f.gets(4).inspect}"
  end

  # 4d. Concurrent threads reading pipes (short and >512B lines, \n and custom sep, chomp)
  results = Array.new(4)
  threads = 4.times.map do |ti|
    Thread.new do
      rd, wr = IO.pipe
      writer = Thread.new do
        20.times do |k|
          if ti.even?
            payload = (k == 10) ? ("L" * 700) : "t#{ti}-#{k}"
            wr.write("#{payload}\r\n")
          else
            payload = (k == 10) ? ("M" * 700) : "t#{ti}-#{k}"
            wr.write("#{payload}|")
          end
        end
        wr.close
      end
      got = []
      if ti.even?
        while (l = rd.gets(chomp: true))
          got << l.bytesize
        end
      else
        while (l = rd.gets("|", chomp: true))
          got << l.bytesize
        end
      end
      rd.close
      writer.join
      results[ti] = got
    end
  end
  threads.each(&:join)
  4.times do |ti|
    puts "pipe_t#{ti}: count=#{results[ti].length} max=#{results[ti].max} sum=#{results[ti].sum}"
  end
ensure
  [p1, p2, p3, p4].each { |p| File.delete(p) if File.exist?(p) }
end
