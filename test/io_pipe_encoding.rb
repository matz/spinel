def transfer(encoding)
  r, w = IO.pipe(encoding)
  w.write("hello")
  w.close
  p r.external_encoding, r.read.encoding, r.binmode?
  r.close
end
transfer("BINARY")
transfer(Encoding::UTF_8)
transfer(Encoding::ASCII_8BIT)
pair = IO.pipe("UTF-8", nil)
p pair.first.external_encoding, pair.last.external_encoding
pair.each(&:close)
p IO.pipe("ASCII-8BIT") { |r, w| w.write("x"); w.close; r.read.encoding }
IO.pipe(binmode: true) { |r, w| p r.binmode?, w.binmode? }
ends = nil
IO.pipe("BINARY") { |r, w| ends = [r, w] }
p ends.map(&:closed?)
IO.pipe("BINARY", nil, binmode: true) { |r, w| p [r.binmode?, w.binmode?, r.external_encoding] }
IO.pipe(textmode: true) { |r, w| w.write("t"); w.close; p r.read, r.binmode? }
