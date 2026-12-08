# String#encode's newline options: universal_newline:/lf_newline: read CRLF
# and CR as LF, crlf_newline: writes LF as CRLF, cr_newline: as CR, and a
# newline: symbol names one of them over the flags.
s = "a\r\nb\rc\nd"
p s.encode(universal_newline: true)
p s.encode(lf_newline: true)
p s.encode(crlf_newline: true)
p s.encode(cr_newline: true)
p s.encode(crlf_newline: false)
p s.encode("UTF-8", universal_newline: true)
p s.encode(newline: :crlf)
p s.encode(newline: :universal)
p s.encode(newline: :cr, crlf_newline: true)
p s.encode(newline: nil)
p "\xFF\n".b.encode(crlf_newline: true).encoding
t = +"x\ny"
t.encode!(crlf_newline: true)
p t
begin
  s.encode(cr_newline: true, crlf_newline: true)
rescue Encoding::ConverterNotFoundError => e
  puts e.message
end
begin
  s.encode(newline: :foo)
rescue ArgumentError => e
  puts e.message
end
begin
  s.encode(newline: "crlf")
rescue ArgumentError => e
  puts e.message
end
