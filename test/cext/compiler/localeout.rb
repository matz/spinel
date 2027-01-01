require_relative "localeout"

["hello", "héllo", "plain".b, "\xff".b, "a\0b".b].each do |text|
  exported = LocaleOut.locale(text)
  path = LocaleOut.path(text)
  p exported.bytes, exported.encoding.name, exported.equal?(text)
  p path.bytes, path.encoding.name, path.equal?(text)
  p text.encoding.name
end
