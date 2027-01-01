# Scrubbing invalid UTF-8 with a non-ASCII BINARY replacement raises
# Encoding::CompatibilityError in both argument and block forms, before
# validating the replacement as UTF-8. An ASCII-only BINARY replacement works.
[
  ["\x80", "é".b],
  ["\x80", "\xff".b],
  ["\x80", "?".b],
  ["\x80", "\x80"],
  ["a\x80b", "é".b],
  ["a\x80b", "?".b],
].each do |s, repl|
  begin
    res = s.scrub(repl)
    p [:arg, res.bytes, res.encoding.name]
  rescue StandardError => e
    p [:arg, e.class.name]
  end
  begin
    res = s.scrub { repl }
    p [:blk, res.bytes, res.encoding.name]
  rescue StandardError => e
    p [:blk, e.class.name]
  end
end

t = +"\x80"
begin
  t.scrub!("é".b)
  p :ok
rescue StandardError => e
  p [:bang, e.class.name]
end
