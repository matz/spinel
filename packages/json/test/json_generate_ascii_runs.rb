require "json"

# Move each byte that ends a plain run through two consecutive scan blocks.
32.times do |offset|
  prefix = "a" * (32 + offset)
  suffix = "b" * 40
  [["\0", '\u0000'], ["\n", '\n'], ['"', '\"'], ["\\", '\\\\'],
   ["\x7f", "\x7f"], ["é", "é"], ["🦞", "🦞"]].each do |raw, escaped|
    expected = '"' + prefix + escaped + suffix + '"'
    raise "wrong output at #{offset}" unless JSON.generate(prefix + raw + suffix) == expected
  end
end
puts "ok"
