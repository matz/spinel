[63, 64, 65, 1023, 1024, 1025, 8192].each do |size|
  piece = "a" * size
  text = +"<"
  text << piece << ">"
  text << text
  GC.start
  p text == ("<" + piece + ">") * 2

  bytes = +"".b
  bytes << piece << "\x00\xff".b
  bytes << ("b" * (size * 4))
  GC.start
  p bytes.bytesize, bytes.getbyte(size), bytes.getbyte(size + 1), bytes.encoding.name
end
