# Psych checks a load's input is UTF-8 before the scanner reads it, as
# libyaml's reader does: an invalid or incomplete sequence raises
# Psych::SyntaxError (not Encoding::CompatibilityError), a binary String is
# checked too, and the error carries the reader's mark and byte offset.
require "psych"

cases = [
  ["valid utf8", "a: \xE3\x81\x82".dup.force_encoding(Encoding::UTF_8)],
  ["valid nonascii binary", "a: \xC3\xA9\n".dup.force_encoding(Encoding::BINARY)],
  ["bom valid binary", "\xEF\xBB\xBFa: 1\n".dup.force_encoding(Encoding::BINARY)],
  ["bom valid utf8", "\uFEFFa: 1\n".dup.force_encoding(Encoding::UTF_8)],
  ["short trailing invalid", "--- ok\n---\na: \xFF".dup.force_encoding(Encoding::UTF_8)],
  ["leading", "a: \xFF".dup.force_encoding(Encoding::UTF_8)],
  ["binary", "a: \xFF".dup.force_encoding(Encoding::BINARY)],
  ["truncated", "k: \xC3".dup.force_encoding(Encoding::UTF_8)],
  ["trailing", "a: \xC3(".dup.force_encoding(Encoding::UTF_8)],
  ["overlong", "a: \xC0\xAF".dup.force_encoding(Encoding::UTF_8)],
  ["surrogate", "a: \xED\xA0\x80".dup.force_encoding(Encoding::UTF_8)],
  ["too high", "a: \xF4\x90\x80\x80".dup.force_encoding(Encoding::UTF_8)],
  ["second line", "a: 1\nb: \xFF\n".dup.force_encoding(Encoding::UTF_8)],
  ["bom binary", "\xEF\xBB\xBFa: \xFF".dup.force_encoding(Encoding::BINARY)],
]

cases.each do |label, src|
  begin
    v = Psych.safe_load(src)
    puts "#{label}: loaded #{v.inspect}"
  rescue Psych::SyntaxError => e
    puts "#{label}: #{e.class}: #{e.message}"
    p [e.file, e.line, e.column, e.offset, e.problem, e.context]
  end
end

bad = "a: \xFF".dup.force_encoding(Encoding::UTF_8)

begin
  Psych.load(bad)
rescue Psych::SyntaxError => e
  puts "load: #{e.class}: #{e.message}"
end

begin
  Psych.unsafe_load(bad)
rescue Psych::SyntaxError => e
  puts "unsafe_load: #{e.class}: #{e.message}"
end

begin
  Psych.load_stream(bad)
rescue Psych::SyntaxError => e
  puts "load_stream: #{e.class}: #{e.message}"
end

begin
  Psych.safe_load_stream(bad)
rescue Psych::SyntaxError => e
  puts "safe_load_stream: #{e.class}: #{e.message}"
end

begin
  Psych.safe_load(bad, filename: "cfg.yml")
rescue Psych::SyntaxError => e
  puts "filename: #{e.class}: #{e.message}"
  p [e.file, e.line, e.column, e.offset, e.problem, e.context]
end

# A valid binary source still loads, and its scalar is UTF-8.
p Psych.safe_load("a: 1\n".dup.force_encoding(Encoding::BINARY))
p Psych.safe_load("a: \xC3\xA9\n".dup.force_encoding(Encoding::BINARY))["a"].encoding

# libyaml's reader checks one 16384-byte window at a time: an invalid byte
# in an unread trailing document is not seen, while reaching it raises.
long_src = ("--- ok\n...\n#" + "x" * 20000 + "\n---\na: \xFF").force_encoding(Encoding::UTF_8)
p Psych.safe_load(long_src)
docs = []
Psych.load_stream(long_src) do |doc|
  docs << doc
  break
end
p docs

consumed = ("#" + "x" * 20000 + "\na: \xFF\n").force_encoding(Encoding::UTF_8)
begin
  Psych.safe_load(consumed)
rescue Psych::SyntaxError => e
  puts "consumed: #{e.message}"
  p [e.offset, e.problem]
end

# CRLF normalization maps the reader window back to the raw byte offsets.
long_crlf = ("--- ok\r\n...\r\n#" + "x" * 20000 + "\r\n---\r\na: \xFF").force_encoding(Encoding::UTF_8)
p Psych.safe_load(long_crlf)
