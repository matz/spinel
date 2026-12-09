# spinel: int64
require "json"

def expect_err(label, klass)
  yield
  puts "#{label}: UNEXPECTED OK"
rescue klass => e
  puts "#{label}: #{e.class}"
end

# 1. Escaped strings: all standard escapes
s_all = JSON.parse('"a\\"b\\\\c\\/d\\be\\ff\\ng\\rh\\ti"')
p [s_all.bytes, s_all.ascii_only?]

# Unicode escapes: NUL, ASCII boundary, 2-byte, 3-byte, surrogate pairs
s_nul = JSON.parse('"a\\u0000b"')
p [:nul, s_nul.bytesize, s_nul.bytes, s_nul.ascii_only?]

s_7f = JSON.parse('"\\u007f"')
p [:u7f, s_7f.bytes, s_7f.ascii_only?]

s_80 = JSON.parse('"\\u0080"')
p [:u80, s_80.bytesize, s_80.length, s_80.bytes, s_80.ascii_only?]

s_7ff = JSON.parse('"\\u07ff"')
p [:u7ff, s_7ff.bytesize, s_7ff.length, s_7ff.bytes, s_7ff.ascii_only?]

s_800 = JSON.parse('"\\u0800"')
p [:u800, s_800.bytesize, s_800.length, s_800.bytes, s_800.ascii_only?]

s_ffff = JSON.parse('"\\uFFFF"')
p [:uffff, s_ffff.bytesize, s_ffff.length, s_ffff.bytes, s_ffff.ascii_only?]

s_surr = JSON.parse('"\\uD83D\\uDE00|\\uD800\\uDC00|\\uDBFF\\uDFFF"')
p [:surr, s_surr.bytesize, s_surr.length, s_surr.codepoints, s_surr.ascii_only?]

# Mixed raw UTF-8 + ASCII escape must NOT be marked ascii_only
s_mixed = JSON.parse("\"caf\u00e9\\nbar\"")
p [:mixed, s_mixed.bytesize, s_mixed.length, s_mixed.ascii_only?]

# Lone high surrogates & invalid escapes
expect_err("lone_hi_eof", JSON::ParserError) { JSON.parse('"\\uD800"') }
expect_err("lone_hi_char", JSON::ParserError) { JSON.parse('"\\uD800x"') }
expect_err("lone_hi_bmp", JSON::ParserError) { JSON.parse('"\\uD800\\u0041"') }
expect_err("lone_hi_badhex", JSON::ParserError) { JSON.parse('"\\uD800\\uDC0z"') }
expect_err("short_u", JSON::ParserError) { JSON.parse('"abc\\u12"') }
expect_err("bad_hex", JSON::ParserError) { JSON.parse('"\\u12zz"') }
expect_err("bad_esc_q", JSON::ParserError) { JSON.parse('"hello\\qworld"') }
expect_err("bad_esc_a", JSON::ParserError) { JSON.parse('"\\a"') }

# Raw control chars with and without allow_control_characters
["\x00", "\x01", "\t", "\n", "\x1f"].each_with_index do |ch, idx|
  raw = "\"prefix_0123456789_#{ch}_suffix_0123456789\""
  expect_err("ctrl_deny_#{idx}", JSON::ParserError) { JSON.parse(raw) }
  ok = JSON.parse(raw, allow_control_characters: true)
  p [:ctrl_ok, idx, ok.bytesize, ok.getbyte(18), ok.ascii_only?]
end

# 2. Scan length boundaries (0..36) and >1KB strings with/without escapes
all_lens_ok = true
(0..36).each do |len|
  orig = "a" * len
  parsed = JSON.parse("\"#{orig}\"")
  all_lens_ok &&= (parsed == orig && parsed.ascii_only? && parsed.bytesize == len)
  if len > 0
    # Non-ASCII byte at each position near end
    orig_u = ("b" * (len - 1)) + "\u00e9"
    pu = JSON.parse("\"#{orig_u}\"")
    all_lens_ok &&= (pu == orig_u && !pu.ascii_only? && pu.length == len)
  end
end
p [:scan_boundaries, all_lens_ok]

# Long >1KB unescaped & escaped (start, middle, end)
long_plain = "0123456789abcdef" * 80 # 1280 bytes
p_plain = JSON.parse("\"#{long_plain}\"")
p [:long_plain, p_plain == long_plain, p_plain.bytesize, p_plain.ascii_only?]

p_esc_start = JSON.parse("\"\\n#{long_plain}\"")
p [:long_esc_start, p_esc_start == "\n#{long_plain}", p_esc_start.bytesize, p_esc_start.ascii_only?]

half = "0123456789abcdef" * 40
p_esc_mid = JSON.parse("\"#{half}\\t#{half}\"")
p [:long_esc_mid, p_esc_mid == "#{half}\t#{half}", p_esc_mid.bytesize, p_esc_mid.ascii_only?]

p_esc_end = JSON.parse("\"#{long_plain}\\\"\"")
p [:long_esc_end, p_esc_end == "#{long_plain}\"", p_esc_end.bytesize, p_esc_end.ascii_only?]

p_esc_uni = JSON.parse("\"#{half}\\u00e9\\uD83D\\uDE00#{half}\"")
p [:long_esc_uni, p_esc_uni == "#{half}\u00e9\u{1F600}#{half}", p_esc_uni.bytesize, p_esc_uni.length, p_esc_uni.ascii_only?]

# 3. symbolize_names: true
# Array of objects hitting cache + nested objects & arrays
arr_src = "[" + (0...5).map { |i|
  "{\"id\":#{i},\"name\":\"n#{i}\",\"nested\":{\"ok\":true,\"vals\":[1,#{i}]}}"
}.join(",") + "]"
arr_sym = JSON.parse(arr_src, symbolize_names: true)
p [:sym_arr, arr_sym.length, arr_sym[0], arr_sym[4][:nested][:vals]]

# Many distinct keys (more than 63) inside an array of objects
many_keys_obj = "{" + (0...75).map { |i| "\"k#{i}\":#{i}" }.join(",") + "}"
many_sym = JSON.parse("[#{many_keys_obj},#{many_keys_obj}]", symbolize_names: true)
p [:sym_many_keys, many_sym[0].size, many_sym[1][:k0], many_sym[1][:k74], many_sym[0] == many_sym[1]]

# Duplicate keys with symbolize_names
dup_ok = JSON.parse('{"a":1,"b":2,"a":3}', symbolize_names: true, allow_duplicate_key: true)
p [:sym_dup_allow, dup_ok.keys, dup_ok[:a], dup_ok[:b]]
expect_err("sym_dup_deny", JSON::ParserError) do
  JSON.parse('{"a":1,"b":2,"a":3}', symbolize_names: true, allow_duplicate_key: false)
end

# Escaped keys, embedded NUL key, unicode keys, empty key, non-alpha keys, long key (>55 bytes), empty object
long_key = "k" * 70
special_sym = JSON.parse(
  "{\"a\\nb\":1,\"a\\\\b\":2,\"a\\\"b\":3,\"a\\u0000b\":4,\"\\u00e9\":5,\"\\uD83D\\uDE00\":6," \
  "\"caf\u00e9\":7,\"\":8,\"123\":9,\"_under\":10,\"-dash\":11,\"#{long_key}\":12,\"empty\":{}}",
  symbolize_names: true
)
p [
  :sym_special,
  special_sym[:"a\nb"],
  special_sym[:"a\\b"],
  special_sym[:"a\"b"],
  special_sym[:"a\x00b"],
  special_sym[:"\u00e9"],
  special_sym[:"\u{1F600}"],
  special_sym[:"caf\u00e9"],
  special_sym[:""],
  special_sym[:"123"],
  special_sym[:_under],
  special_sym[:"-dash"],
  special_sym[long_key.to_sym],
  special_sym[:empty]
]

# symbolize_names + create_additions => ArgumentError
expect_err("sym_additions", ArgumentError) do
  JSON.parse('{"a":1}', symbolize_names: true, create_additions: true)
end

# symbolize_names + object_class
class CustomMap
  attr_reader :pairs
  def initialize
    @pairs = []
  end
  def []=(k, v)
    @pairs << [k, v]
  end
end
cm = JSON.parse('{"x":1,"y":{"z":2}}', symbolize_names: true, object_class: CustomMap)
p [:sym_obj_class, cm.pairs[0], cm.pairs[1][0], cm.pairs[1][1].pairs]

# symbolize_names + allow_control_characters
ctrl_sym = JSON.parse("{\"a\tb\":42}", symbolize_names: true, allow_control_characters: true)
p [:sym_ctrl, ctrl_sym[:"a\tb"]]

# 4. JSON.generate with ascii_only & script_safe
long_ascii = "https://example.com/path/to/resource/" + ("a" * 80) + "/end"
esc_doc = {
  "url" => long_ascii,
  "tag" => "</script>\u2028\u2029",
  "uni" => "plain text before \u00e9 and \u{1F600} and plain text after " + ("x" * 40),
  "ctrl" => "a\x00b\nc\"d\\e"
}
g_ascii = JSON.generate(esc_doc, ascii_only: true)
g_script = JSON.generate(esc_doc, script_safe: true)
g_both = JSON.generate(esc_doc, ascii_only: true, script_safe: true)
p [:gen_ascii_only, g_ascii.ascii_only?, g_ascii.include?("\\u00e9"), g_ascii.include?("\\ud83d\\ude00"), JSON.parse(g_ascii) == esc_doc]
p [:gen_script_safe, g_script.include?("<\\/script>"), g_script.include?("\\u2028"), g_script.include?("\\u2029"), !g_script.include?("\\u00e9"), JSON.parse(g_script) == esc_doc]
p [:gen_both, g_both.ascii_only?, g_both.include?("<\\/script>"), g_both.include?("\\u2028"), g_both.include?("\\ud83d\\ude00"), JSON.parse(g_both) == esc_doc]

# 5. JSON.pretty_generate: deep nesting (>32, >40, 65 levels), custom indent, mixed containers
[32, 33, 42, 65].each do |depth|
  v = 1
  depth.times { v = [v] }
  out = JSON.pretty_generate(v)
  if JSON.respond_to?(:__pretty_generate)
    raise "c_pretty array depth #{depth} mismatch" unless JSON.__pretty_generate(v) == out
  end
  lines = out.split("\n")
  # Line at index `depth` should have `depth * 2` leading spaces before "1"
  p [:pretty_depth, depth, lines.size, lines[depth] == ("  " * depth) + "1", lines[depth + 1] == ("  " * (depth - 1)) + "]", JSON.parse(out) == v]
end

deep_h = { "leaf" => true }
40.times { |i| deep_h = { "d#{i}" => deep_h } }
out_h = JSON.pretty_generate(deep_h)
if JSON.respond_to?(:__pretty_generate)
  raise "c_pretty hash depth 40 mismatch" unless JSON.__pretty_generate(deep_h) == out_h
end
p [:pretty_deep_hash, out_h.include?(("  " * 41) + "\"leaf\": true"), JSON.parse(out_h) == deep_h]

# Custom indent
p [:pretty_custom, JSON.pretty_generate({ "a" => [1, 2], "b" => {} }, indent: "\t", space: "  ")]

# Hash with key#to_s mutating the hash during serialization
mut_h = {}
class ClearKey
  def initialize(target)
    @target = target
  end
  def to_s
    @target.clear
    "cleared"
  end
end
mut_h[ClearKey.new(mut_h)] = 1
mut_h["second"] = 2
p [:mut_compact, JSON.generate(mut_h)]
mut_h2 = {}
mut_h2[ClearKey.new(mut_h2)] = 1
mut_h2["second"] = 2
mut_pretty_out = JSON.pretty_generate(mut_h2)
if JSON.respond_to?(:__pretty_generate)
  mut_h3 = {}
  mut_h3[ClearKey.new(mut_h3)] = 1
  mut_h3["second"] = 2
  raise "c_pretty mut mismatch" unless JSON.__pretty_generate(mut_h3) == mut_pretty_out
end
p [:mut_pretty, mut_pretty_out]

# Hash with a Class key whose self.to_s clears the hash and triggers GC
$cls_mut_h = nil
class ClearClassKey
  def self.to_s
    $cls_mut_h.clear
    GC.start
    "cls_cleared"
  end
end
$cls_mut_h = { ClearClassKey => 1, "second" => 2 }
p [:cls_mut_compact, JSON.generate($cls_mut_h)]
$cls_mut_h = { ClearClassKey => 1, "second" => 2 }
cls_pretty_out = JSON.pretty_generate($cls_mut_h)
if JSON.respond_to?(:__pretty_generate)
  $cls_mut_h = { ClearClassKey => 1, "second" => 2 }
  raise "c_pretty cls mut mismatch" unless JSON.__pretty_generate($cls_mut_h) == cls_pretty_out
end
p [:cls_mut_pretty, cls_pretty_out]

# Hash with a Class key whose self.to_s raises after growing the output buffer
class RaiseClassKey
  def self.to_s
    raise RuntimeError, "class key boom"
  end
end
expect_err("cls_key_raise", RuntimeError) do
  JSON.generate({ "pad" => ("x" * 600), RaiseClassKey => 1 })
end

# 6. Number boundary parsing (18-digit fast path, 19-digit, int64 max/min, bignum, floats)
nums = JSON.parse('[0,-0,1,-1,999999999999999999,-999999999999999999,9223372036854775807,-9223372036854775808,9223372036854775808,0.0,-0.0,1.25,1e20,1e-20,1234567890123456.5]')
p [:nums, nums, nums[10].to_s]
