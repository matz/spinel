text = "a\r\nb\rc\nd"
p text.encode(universal_newline: true), text.encode(lf_newline: true)
p text.encode(crlf_newline: true), text.encode(cr_newline: true)
p text.encode(newline: :cr, crlf_newline: true), text.encode(cr_newline: false)
p "é\n".encode("US-ASCII", fallback: { "é" => "e" }, newline: :crlf)
bytes = +"a\x00\nb".b
p bytes.encode!(newline: :crlf).equal?(bytes), bytes.bytes, bytes.encoding
begin
  text.encode(cr_newline: true, crlf_newline: true)
rescue Encoding::ConverterNotFoundError => e
  puts e.message
end
begin
  text.encode(newline: :other)
rescue ArgumentError => e
  puts e.message
end
