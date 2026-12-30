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

# Compatibility checks use the whole argument, but only bytes actually
# written count when checking the encoding of the next argument.
def formatted_bytes(fmt, args)
  result = fmt % args
  p [result.bytes, result.encoding.name]
rescue Encoding::CompatibilityError, RangeError, ArgumentError => e
  p e.class.name
end
formatted_bytes("%.0s%s", ["é", "\xff".b])
formatted_bytes("%.1s%s", ["aé", "\xff".b])
formatted_bytes("%.0s%s", ["\xff".b, "é"])
formatted_bytes("%c".b, ["é"])
formatted_bytes("%c", ["\xff".b])
formatted_bytes("é%c", ["\xff".b])
formatted_bytes("%c%s", ["é", "\xff".b])
formatted_bytes("%c%s", ["aé", "\xff".b])
formatted_bytes("%c", ["\0"])
formatted_bytes("%c".b, [233])
formatted_bytes("%c".b, [256])
formatted_bytes("%c%.0s", [233, "\xff".b])
formatted_bytes("%3c", [""])
formatted_bytes("%-3c".b, ["".b])
formatted_bytes("%3c", ["\0"])
formatted_bytes("%c".b, [-1])
formatted_bytes("%c".b, [0x110000])
formatted_bytes("%c", [0x110000])
