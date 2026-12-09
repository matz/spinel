# frozen_string_literal: true
# spinel: int64
# Edge tests for rt-opt2-math-bigint-cold:
# BigInt#digits (via sp_bigint_digits_buf), Complex#**, Integer#to_s(base)/bit_length/digits,
# Dir.glob/entries/read, File.join/basename/realpath, String#encode.

require "fileutils"
require "tmpdir"

def as_poly(x, keep)
  keep ? x : "str"
end

# ---- 1. BigInt#digits (poly receiver exercises sp_bigint_digits_buf directly) ----
bigint_vals = [
  1 << 64,
  (1 << 256) - 1,
  10 ** 50,
  (1 << 512) + 123456789,
  10 ** 18,
  10 ** 27,
  (1 << 100) - (1 << 100), # zero via bigint arithmetic
  (1 << 2100) + 987654321  # > 64 limbs (heap scratch path)
]
bigint_bases = [2, 3, 8, 10, 16, 36, 256, 1 << 32, 1 << 40, (1 << 33) + 7]

big_zero = (1 << 100) - (1 << 100)
big_one = (1 << 100) >> 100

bigint_vals.each_with_index do |v, vi|
  pv = as_poly(v, true)
  bigint_bases.each do |b|
    ds = pv.digits(b)
    # Verify round-trip reconstruction and no leading zero digits (except [0] for 0)
    ok_top = (v == 0) ? (ds == [0]) : (ds.length > 0 && ds[-1] != 0)
    acc = big_zero
    pow = big_one
    ds.each do |d|
      acc = acc + (pow * d)
      pow = pow * b
    end
    puts "big[#{vi}] base=#{b} len=#{ds.length} ok=#{acc == v && ok_top} head=#{ds[0]} tail=#{ds[-1]}"
  end
end

# BigInt#digits error order: receiver sign checked before radix (both poly and concrete)
[[-10**30, 1], [-10**30, -2], [10**30, -2], [10**30, 1], [10**30, 0]].each do |v, b|
  begin
    as_poly(v, true).digits(b)
    puts "no_err"
  rescue Math::DomainError
    puts "big_digits_err(#{v < 0 ? 'neg' : 'pos'},#{b}): DomainError"
  rescue ArgumentError => e
    puts "big_digits_err(#{v < 0 ? 'neg' : 'pos'},#{b}): ArgumentError #{e.message}"
  end
end

# ---- 2. Complex#** ----
puts "c_pow_0: #{1i ** 0}"
puts "c_pow_1: #{1i ** 1}"
puts "c_pow_1e9: #{1i ** 1_000_000_000}"
puts "c_pow_neg_1e9_1: #{1i ** -1_000_000_001 == -1i}"
puts "c_pow_1p1i_20: #{(1 + 1i) ** 20}"
z_neg4 = (1 + 1i) ** -4
puts "c_pow_1p1i_neg4: #{z_neg4 == Complex(-0.25, 0)} re=#{z_neg4.real.to_f} im=#{z_neg4.imag.to_f}"
puts "c_pow_0_0: #{(0 + 0i) ** 0}"
begin
  p((0 + 0i) ** -1)
rescue ZeroDivisionError
  puts "c_pow_0_neg1: ZeroDivisionError"
end
inf_c = 1.0 / 0.0 + 0i
puts "c_pow_inf_0: #{inf_c ** 0}"
puts "c_pow_inf_1: #{inf_c ** 1}"
puts "c_pow_inf_2: #{inf_c ** 2}"
puts "c_pow_inf_f1: #{Complex(1.0 / 0.0, 0.0) ** 1}"
z1024 = Complex(2, 0) ** 1024
z1025 = Complex(2, 0) ** 1025
puts "c_pow_2_1024: re=#{z1024.real.to_f} im=#{z1024.imag.to_f}"
puts "c_pow_2_1025: re=#{z1025.real.to_f} im=#{z1025.imag.to_f}"
puts "c_pow_2f_1024: #{Complex(2.0, 0) ** 1024}"
puts "c_pow_2f_1025: #{Complex(2.0, 0) ** 1025}"

# ---- 3. Integer#to_s(base), bit_length, digits ----
int_vals = [0, 1, -1, 255, -255, 123456789, -(1 << 62), (1 << 62) - 1, -9223372036854775807 - 1]
[2, 4, 8, 10, 16, 32, 36].each do |b|
  puts "to_s(#{b}): #{int_vals.map { |x| x.to_s(b) }.join(',')}"
end
[-2, 0, 1, 37].each do |b|
  begin
    42.to_s(b)
    puts "no_err"
  rescue ArgumentError => e
    puts "to_s_err(#{b}): #{e.message}"
  end
end

bl_vals = [0, 1, -1, -2, 127, 128, -128, -129, (1 << 62) - 1, -(1 << 62)]
puts "bit_length: #{bl_vals.map(&:bit_length).join(',')}"
puts "bit_length_poly: #{bl_vals.map { |x| as_poly(x, true).bit_length }.join(',')}"

[0, 1, 123456, (1 << 62) - 1].each do |v|
  pv = as_poly(v, true)
  [2, 8, 10, 16, 36, 1000].each do |b|
    puts "int_digits(#{v},#{b}): #{pv.digits(b).join(',')}"
  end
end
[[-1, 1], [-1, -2], [1, -2], [1, 1], [1, 0]].each do |v, b|
  begin
    as_poly(v, true).digits(b)
    puts "no_err"
  rescue Math::DomainError
    puts "int_digits_err(#{v},#{b}): DomainError"
  rescue ArgumentError => e
    puts "int_digits_err(#{v},#{b}): ArgumentError #{e.message}"
  end
end

# ---- 4. Dir.glob, Dir#entries, Dir#read, File.realpath ----
root = File.join(Dir.tmpdir, "spinel_r2_8_edge_#{Process.pid}")
FileUtils.rm_rf(root)
begin
  FileUtils.mkdir_p("#{root}/sub/deep")
  FileUtils.mkdir_p("#{root}/target")
  File.write("#{root}/top.txt", "a")
  File.write("#{root}/sub/a.rb", "b")
  File.write("#{root}/sub/deep/b.rb", "c")
  File.write("#{root}/target/inside.rb", "d")
  File.symlink("#{root}/target", "#{root}/sub/link_dir")

  puts "glob_rec: #{Dir.glob("**/*", base: root).join(',')}"
  puts "glob_rec_rb: #{Dir.glob("**/*.rb", base: root).join(',')}"
  puts "glob_dir_slash: #{Dir.glob("sub/*/", base: root).join(',')}"

  d = Dir.open("#{root}/sub")
  ents = d.entries.sort
  d.rewind
  read_ents = []
  while (e = d.read)
    read_ents << e
  end
  d.close
  puts "dir_entries: #{ents.join(',')}"
  puts "dir_read_match: #{read_ents.sort == ents}"
  puts "realpath_match: #{File.realpath("#{root}/sub/link_dir") == File.realpath("#{root}/target")}"
ensure
  FileUtils.rm_rf(root)
end

# ---- 5. File.join & File.basename ----
puts "join_short: #{File.join("a", "b", "c")}"
puts "join_slashes: #{File.join("/a/", "/b/", "c")}"
puts "join_empty: #{File.join("", "a", "")}"
long_part = "x" * 300
joined_long = File.join(long_part, long_part)
puts "join_long: len=#{joined_long.bytesize} ok=#{joined_long == "#{long_part}/#{long_part}"}"

bn_cases = [
  ["/a/b/foo.rb", ".rb"],
  ["/a/b/foo.tar.gz", ".*"],
  ["/a/b/.bashrc", ".*"],
  ["/a/b/.bashrc.bak/", ".*"],
  ["/", ".*"],
  ["/", "/"],
  ["///", "/"],
  ["", ".*"],
  ["", ".rb"],
  ["/dir/.rb", ".rb"],
  ["/dir/foo.", ".*"],
  ["/dir/foo.rb", ".py"],
]
bn_cases.each do |p_arg, suf|
  puts "basename(#{p_arg.inspect},#{suf.inspect}): #{File.basename(p_arg, suf).inspect}"
end

# ---- 6. String#encode ----
s_ascii = "hello world 123"
b1 = s_ascii.encode("BINARY")
puts "enc_u2b: #{b1 == s_ascii} enc=#{b1.encoding.name} fresh=#{!b1.equal?(s_ascii)}"
u1 = b1.encode("UTF-8")
puts "enc_b2u: #{u1 == s_ascii} enc=#{u1.encoding.name} fresh=#{!u1.equal?(b1)}"
a1 = s_ascii.encode("US-ASCII")
puts "enc_u2a: #{a1 == s_ascii} ascii=#{a1.ascii_only?} fresh=#{!a1.equal?(s_ascii)}"

# Non-ASCII UTF-8 -> BINARY with undef: :replace
s_utf8 = "caf\u00e9"
puts "enc_nonascii_rep: #{s_utf8.encode("BINARY", undef: :replace, replace: "?").inspect}"

# Newline decorators (with and without matching chars)
nl_plain = "abc def"
puts "nl_univ_noop: #{nl_plain.encode("UTF-8", universal_newline: true).inspect}"
puts "nl_crlf_noop: #{nl_plain.encode("UTF-8", crlf_newline: true).inspect}"
nl_crlf = "a\r\nb\rc\n"
puts "nl_univ: #{nl_crlf.encode("UTF-8", universal_newline: true).inspect}"
puts "nl_lf: #{nl_crlf.encode("UTF-8", lf_newline: true).inspect}"
puts "nl_tocrlf: #{"a\nb\n".encode("UTF-8", crlf_newline: true).inspect}"
puts "nl_tocr: #{"a\nb\n".encode("UTF-8", cr_newline: true).inspect}"

# Compatibility error preserved on same-encoding encode with incompatible replace
begin
  "abc".encode("US-ASCII", "US-ASCII", invalid: :replace, replace: "\u00e9")
  puts "compat_no_err"
rescue Encoding::CompatibilityError
  puts "compat_err: CompatibilityError"
end
