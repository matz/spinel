require "json"

# Plain Strings at 0, 1, 15, 16, 17, 31, 32, 33 bytes (compact, pretty, hash keys, top-level)
[0, 1, 15, 16, 17, 31, 32, 33].each do |n|
  s = "a" * n
  puts JSON.generate(s)
  puts JSON.generate([s, { s => s }])
  puts JSON.pretty_generate([s])
end

# Escapes at first byte, last byte, and offsets 15 and 16
[
  "\"abc",
  "abc\"",
  "\\" + "a" * 15,
  "a" * 15 + "\"",
  "a" * 15 + "\n",
  "a" * 16 + "\"",
  "a" * 16 + "\\",
  "a" * 16 + "\x01",
  "a" * 15 + "\"" + "b" * 16,
  "a" * 16 + "\"" + "b" * 16,
  "a" * 31 + "\t",
  "a" * 32 + "\r",
].each do |s|
  puts JSON.generate([s])
end

# Non-ASCII UTF-8 at block boundaries (offsets 14, 15, 16, 31, 32)
[
  "a" * 14 + "é" + "b" * 16,
  "a" * 15 + "é" + "b" * 16,
  "a" * 16 + "é" + "b" * 16,
  "a" * 15 + "あ" + "b" * 16,
  "a" * 16 + "あ" + "b" * 16,
  "a" * 31 + "😀",
  "a" * 32 + "😀",
].each do |s|
  puts JSON.generate([s])
  puts JSON.generate([s], ascii_only: true)
end

# script_safe and ascii_only options (round-trip via JSON.parse so output matches across json 2.x/3.x)
ss_in = ["a" * 15 + "/b", "a" * 16 + "/b", "a" * 16 + "\u2028" + "\u2029"]
p JSON.parse(JSON.generate(ss_in, script_safe: true)) == ss_in
puts JSON.generate(["a" * 15 + "é", "a" * 16 + "é"], ascii_only: true)
p JSON.parse(JSON.generate(["a" * 16 + "é/"], ascii_only: true, script_safe: true)) == ["a" * 16 + "é/"]

# Invalid UTF-8 at short, 16-byte boundary, and tail positions must raise JSON::GeneratorError
[
  "\xFF",
  "a" * 15 + "\xFF",
  "a" * 16 + "\xFF",
  "a" * 20 + "\xC3",
  ("a" * 16 + "\xFF").b,
].each do |bad|
  begin
    JSON.generate([bad])
    puts "NO ERROR"
  rescue JSON::GeneratorError => e
    puts e.class
  end
end

# Move output buffer onto GC heap via user #to_json, then grow past 64 KB with typed containers
class JsonHeapTrigger
  def to_json(*)
    '"trigger"'
  end
end
str_arr = Array.new(80) { |i| "s#{i}_" * 180 }
str_str = {}
40.times { |i| str_str["k_#{i}_" + ("x" * 30)] = "v_#{i}_" + ("y" * 200) }
str_int = {}
30.times { |i| str_int["ik_#{i}_" + ("w" * 40)] = i * 7 }
doc = [JsonHeapTrigger.new, str_arr, str_str, str_int]
gen_compact = JSON.generate(doc)
gen_pretty = JSON.pretty_generate(doc)
p gen_compact.bytesize > 65_536, gen_pretty.bytesize > gen_compact.bytesize
p JSON.parse(gen_compact) == ["trigger", str_arr, str_str, str_int]
p JSON.parse(gen_pretty) == JSON.parse(gen_compact)
