source = "あ\0<>&\"'"
p source.encode(xml: :text)
p source.encode(xml: :attr)
p source.encode(xml: nil)
p source
p "".encode(xml: :attr)
p "\xFF&".b.encode(xml: :text).bytes
p "&".encode("US-ASCII").encode(xml: :text).encoding.name

Encoding.default_internal = Encoding::UTF_8
p "é&".encode(xml: :text)
converted = "&".b.encode(xml: :text)
p [converted, converted.encoding.name]

[:other, "text", false].each do |mode|
  begin
    "".encode(xml: mode)
  rescue ArgumentError => error
    p [error.class, error.message]
  end
end

Encoding.default_internal = nil
p "é<".encode("UTF-8", xml: :text)
p "é\"".encode(Encoding::UTF_8, "UTF-8", xml: :attr)
p "<".encode("US-ASCII", xml: :text).encoding.name
p "<".b.encode("UTF-8", xml: :text).encoding.name
p "\xFF<".dup.force_encoding("UTF-8").encode("UTF-8", xml: :text).bytes
p "\xFF<".b.encode("ASCII-8BIT", xml: :text).bytes

s = +"<&>"
p s.encode!(xml: :attr).equal?(s), s
p s.encode!("UTF-8", xml: :text), s
["<".freeze, "".freeze].each do |frozen|
  begin
    frozen.encode!(xml: :text)
  rescue FrozenError => error
    p error.class
  end
end

["US-ASCII", "ASCII-8BIT", "UTF-8"].each do |to|
  [+"a<", "a<".b, "a<".encode("US-ASCII")].each do |source|
    source.encode!(to, xml: :text)
    p [source, source.encoding.name]
    source.encode!(to)
    p source.encoding.name
  end
end

s = "<".b
s.encode!("UTF-8")
s << "é"
p s, s.encoding.name, s.size
s = +"a<"
p s.encode!("US-ASCII").encoding.name

s = "a\r\n<\n\"\r"
[:text, :attr].each do |mode|
  p s.encode(xml: mode, universal_newline: true), s.encode(xml: mode, newline: :crlf)
  p s.encode("US-ASCII", xml: mode, cr_newline: true), s.encode(xml: mode, newline: nil)
end
p "é\n&".dup.encode!(xml: :text, crlf_newline: true)

s = "a\n<".encode("US-ASCII")
p s.encode(crlf_newline: true).encoding, s.encode(xml: :attr, crlf_newline: true).encoding
p s.dup.encode!(crlf_newline: true).encoding, s.dup.encode!("UTF-8", crlf_newline: true).encoding

p "é<".encode("UTF-8", nil, xml: :text)
p "a<\n".encode("US-ASCII", nil, xml: :attr, crlf_newline: true).encoding.name
s = "a<".b
s.encode!("UTF-8", nil, xml: :text)
p s, s.encoding.name
