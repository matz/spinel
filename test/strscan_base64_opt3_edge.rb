require "strscan"
require "base64"

puts "=== StringScanner anchored matching ==="

# Mismatch must not scan ahead to a later occurrence (literal, prefix, class, required, anchor, backref)
s = StringScanner.new("xxx foo bar == 123 abba\nline2 end")
p s.scan(/foo/)
p s.scan(/bar\w*/)
p s.scan(/==/)
p s.scan(/[0-9]+/)
p s.scan(/[a-z]+2/)
p s.scan(/^line2/)
p s.scan(/end$/)
p s.scan(/([a-z])([a-z])\2\1/)
p [s.pos, s.matched?]

# Match at start, mid, and end
s = StringScanner.new("foo 123 bar")
p [s.match?(/foo/), s.pos, s.matched, s.matched_size]
p [s.check(/foo/), s.pos, s.matched]
p [s.scan(/foo/), s.pos, s.matched, s.pre_match, s.post_match]
p [s.skip(/\s+/), s.pos, s.matched]
p [s.scan(/(\d+)/), s[0], s[1], s.captures, s.pos]
p [s.scan(/\s+/), s.scan(/bar/), s.pos, s.eos?]

# pos == len edge cases (empty matches and mismatches at end)
p [s.scan(/a/), s.matched?, s.pos]
p [s.check(//), s.matched?, s.matched, s.pos]
p [s.match?(/\z/), s.pos]
p [s.scan(/$/), s.matched, s.pos]
p [s.scan(/\G/), s.matched, s.pos]
p [s.scan(""), s.matched, s.pos]
p [s.scan("x"), s.matched?, s.pos]

# Empty matches at start, mid, and end
s = StringScanner.new("ab")
p [s.scan(//), s.pos, s.matched]
p [s.scan(/z*/), s.pos, s.matched]
p [s.scan("a"), s.pos]
p [s.scan(/\b/), s.pos, s.matched?]
p [s.scan(""), s.pos, s.matched]
p [s.scan("b"), s.pos]
p [s.scan(/z*/), s.pos, s.matched]

# \K behavior: scan/skip advance from pointer to match end; matched/pre/post start at \K
s = StringScanner.new("key=value;next=val2")
p [s.scan(/key=\K\w+/), s.pos, s.matched, s.pre_match, s.post_match, s.matched_size]
p [s.scan(/next=\K\w+/), s.pos, s.matched?]
p [s.skip(/;\Knext=/), s.pos, s.matched, s.pre_match]
p [s.check(/val\K\d+/), s.pos, s.matched]
p [s.match?(/val\K\d+/), s.pos, s.matched]

# \G behavior with fixed_anchor: false and fixed_anchor: true
[false, true].each do |fa|
  s = StringScanner.new("abc def", fixed_anchor: fa)
  p [fa, :g0, s.scan(/\Gabc/), s.pos]
  p [fa, :g1, s.scan(/\Gdef/), s.pos]
  p [fa, :g2, s.skip(/\G /), s.pos]
  p [fa, :g3, s.scan(/\Gdef/), s.pos]
end

# ^, $, \A, \z, lookbehind with fixed_anchor: false vs true
[false, true].each do |fa|
  s = StringScanner.new("ab\ncd\n", fixed_anchor: fa)
  s.pos = 1
  p [fa, :bol_mid, s.scan(/^b/), s.pos]
  p [fa, :bot_mid, s.scan(/\Ab/), s.pos]
  p [fa, :lb_mid, s.scan(/(?<=a)b/), s.pos]
  s.pos = 1
  p [fa, :eol_mid, s.scan(/b$/), s.pos]
  p [fa, :nl, s.scan(/\n/), s.pos]
  p [fa, :bol_line2, s.scan(/^cd/), s.pos]
  p [fa, :eol_z, s.scan(/\n\z/), s.pos]
end

# Backreference / backtracking patterns anchored at pos
s = StringScanner.new("xy abba")
p [s.scan(/([a-z])([a-z])\2\1/), s.pos]
s.pos = 3
p [s.scan(/([a-z])([a-z])\2\1/), s[1], s[2], s.pos]

# Binary and UTF-8 strings (valid and invalid UTF-8)
u = StringScanner.new("café 日本語 end")
p [u.scan(/café/), u.pos, u.charpos]
p [u.skip(/ /), u.scan(/日本語/), u.pos, u.charpos]
p [u.scan(/ end/), u.eos?]

bin = StringScanner.new("a\x00\xFFb\x00c".b)
p [bin.scan(/a\x00/n), bin.pos]
p [bin.scan(/\xFFb/n), bin.pos]
p [bin.scan("\x00c".b), bin.eos?]

bad = StringScanner.new("abc\xFFdef")
p [bad.scan("abc"), bad.pos]
begin
  bad.scan(/def/)
  puts "unexpected"
rescue ArgumentError => e
  p [:invalid_utf8, e.message]
end

puts "=== StringScanner literal forward search ==="

# 0-byte, 1-byte, multi-byte, overlapping, embedded-NUL, UTF-8, and non-matching literals
s = StringScanner.new("aaaaab needle end")
p [s.exist?(""), s.check_until(""), s.scan_until(""), s.pos]
p [s.exist?("b"), s.check_until("b"), s.pos]
p [s.scan_until("aaab"), s.pos, s.matched, s.pre_match, s.post_match]
p [s.skip_until("needle"), s.pos, s.matched]
p [s.exist?("missing"), s.check_until("missing"), s.scan_until("missing"), s.skip_until("missing"), s.matched?, s.pos]
p [s.scan_until("end"), s.pos, s.eos?]
p [s.exist?(""), s.scan_until(""), s.pos, s.matched]
p [s.exist?("x"), s.scan_until("x"), s.matched?]

# Embedded NUL in literal haystack and needle
nul = StringScanner.new("ab\x00cd\x00ef\x00gh".b)
p [nul.scan_until("\x00".b), nul.pos, nul.matched]
p [nul.check_until("\x00e".b), nul.pos]
p [nul.scan_until("\x00ef".b), nul.pos, nul.matched]
p [nul.exist?("\x00z".b), nul.skip_until("\x00gh".b), nul.pos, nul.eos?]

# 2-byte literal & needle longer than remaining text
short = StringScanner.new("xyz")
p [short.scan_until("xyzw"), short.pos]
p [short.scan_until("yz"), short.pos, short.matched]
p [short.scan_until("z"), short.pos]

# UTF-8 multi-byte literal search
ju = StringScanner.new("hello 世界 foo 日本語 bar")
p [ju.scan_until("世界"), ju.pos, ju.matched]
p [ju.skip_until("日本語"), ju.pos, ju.matched]

puts "=== Base64 decode64 edge cases ==="

dec_cases = [
  "",
  "Y",
  "YQ",
  "YQ=",
  "YQ==",
  "YWI",
  "YWI=",
  "YWJj",
  "Y W J j",
  "YW\nJj",
  "YW\r\nJj",
  "  \t\r\nYWJj  \n",
  "Y!W@J#j",
  "YQ==YWJj",
  "YWI=YWJj",
  "YW=Jj",
  "YQ=YWJj",
  "=YWJj",
  "==YWJj",
  "Y=WJj",
  "Y==WJj",
  "Y=Q==",
  "YQ= =",
  "Y=Q=YWJj",
  "YWJj=YWJj",
  "YWJj==YWJj",
  "YWJjY=WJj",
  "YWJjYW=Jj",
  "YWJjYWI=YWJj",
  "YWJj====",
  "====",
  "Y\n=\nQ\n=\nYWJj",
  "YQ\n==\nYWJj",
]
dec_cases.each do |c|
  out = Base64.decode64(c)
  p [c, out, out.encoding.name]
end

# Wrapped 60-char and 76-char with LF and CRLF
sample = (0..127).map(&:chr).join
enc60 = Base64.encode64(sample)
enc60_crlf = enc60.gsub("\n", "\r\n")
enc76 = Base64.strict_encode64(sample).scan(/.{1,76}/).join("\r\n") + "\r\n"
p [Base64.decode64(enc60) == sample,
   Base64.decode64(enc60_crlf) == sample,
   Base64.decode64(enc76) == sample]

puts "=== Base64 lengths 0..100 ==="

all_ok = true
(0..100).each do |len|
  bytes = Array.new(len) { |i| ((i * 37 + 13) & 0xFF).chr }.join.b
  e64 = Base64.encode64(bytes)
  se64 = Base64.strict_encode64(bytes)
  ue64 = Base64.urlsafe_encode64(bytes)
  ue64_np = Base64.urlsafe_encode64(bytes, padding: false)

  # Check encode64 line wrapping structure
  if len == 0
    all_ok &&= (e64 == "")
  else
    lines = e64.split("\n", -1)
    all_ok &&= (lines.last == "")
    lines[0..-2].each_with_index do |ln, idx|
      if idx < lines.length - 2
        all_ok &&= (ln.bytesize == 60)
      else
        all_ok &&= (ln.bytesize > 0 && ln.bytesize <= 60)
      end
    end
    all_ok &&= (e64.delete("\n") == se64)
  end

  # Round-trip all decoders
  all_ok &&= (Base64.decode64(e64) == bytes)
  all_ok &&= (Base64.decode64(se64) == bytes)
  all_ok &&= (Base64.strict_decode64(se64) == bytes)
  all_ok &&= (Base64.urlsafe_decode64(ue64) == bytes)
  all_ok &&= (Base64.urlsafe_decode64(ue64_np) == bytes)

  if [0, 1, 2, 3, 43, 44, 45, 46, 47, 89, 90, 91, 100].include?(len)
    p [len, e64.bytesize, e64.count("\n"), se64.bytesize, ue64_np.bytesize, e64]
  end
end
p [:all_lengths_0_to_100_ok, all_ok]
