# sprintf and String#% start with the format string's encoding, keep it for
# ASCII-only arguments, adopt a non-ASCII argument's encoding when the output
# so far is ASCII-only, and raise Encoding::CompatibilityError on conflict.
[
  ["%s", "".b],
  ["%s", "a".b],
  ["%s", "\0".b],
  ["%s", "\xff".b],
  ["%.0s", "\xff".b],
  ["%-4s", "a".b],
  ["%s".b, "a"],
  ["%s".b, "é"],
  ["%s".b, "\xff".b],
  ["%d".b, 42],
  ["é%s", "a".b],
  ["é%s", "\xff".b],
  ["é%.0s", "\xff".b],
  ["\xff%s".b, "a"],
  ["\xff%s".b, "é"],
  ["%p", "\xff".b],
  ["%p".b, "é"],
  ["\xff%p".b, "é"],
  ["%s\xff".b, "é"],
  ["%sé", "\xff".b],
].each do |fmt, arg|
  begin
    res = sprintf(fmt, arg)
    p [res.bytes, res.encoding.name]
  rescue Encoding::CompatibilityError => e
    p e.class.name
  end
end

p ("%s" % "a".b).encoding.name
p ("%s".b % "a").encoding.name
p (sprintf("%{a}".b, { a: "x" })).encoding.name
p (sprintf("%{a}", { a: "x".b })).encoding.name
begin
  sprintf("é%{a}", { a: "\xff".b })
  p :ok
rescue Encoding::CompatibilityError => e
  p e.class.name
end
