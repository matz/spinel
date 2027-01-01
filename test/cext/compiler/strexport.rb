require_relative "strexport"
before = Encoding.default_external
begin
  [Encoding::UTF_8, Encoding::BINARY, Encoding::US_ASCII].each do |encoding|
    Encoding.default_external = encoding
    ["hello", "héllo", "plain".b, "abc".dup.force_encoding("US-ASCII"), "\xff".b, "\xff".dup.force_encoding("US-ASCII"), "a\0b".b, "", "".b].each do |text|
      exported = StrExport.export(text)
      p [exported.bytes, exported.encoding.name, exported.equal?(text), text.encoding.name]
    end
  end
ensure
  Encoding.default_external = before
end
