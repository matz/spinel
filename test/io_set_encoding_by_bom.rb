require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_bom_#{$$}")
begin
  ["", "abc", "\xef", "\xef\xbb", "\xef\xbb?", "\0\0x", "\xef\xbb\xbfcafé"].each do |text|
    File.binwrite(path, text)
    File.open(path, "rb") do |io|
      p io.set_encoding_by_bom, io.pos, io.external_encoding, io.read.b == text.b
    end
  end
  File.open(path, "rb") do |io|
    p io.set_encoding_by_bom, io.read, io.binmode?
    begin
      io.set_encoding_by_bom
    rescue ArgumentError => e
      puts e.message
    end
  end
  File.open(path, "r") do |io|
    begin
      io.set_encoding_by_bom
    rescue ArgumentError => e
      puts e.message
    end
  end
ensure
  File.delete(path)
end

["\xef\xbb\xbfhello", "\xef\xbb!", "abc"].each do |bytes|
  reader, writer = IO.pipe
  writer.write(bytes)
  writer.close
  reader.binmode
  p reader.set_encoding_by_bom, reader.read.b
  reader.close
end

reader, writer = IO.pipe
writer.write("\xef\xbb\xbfboxed")
writer.close
reader.binmode
boxed_io = [reader, "x"].first
p boxed_io.respond_to?(:set_encoding_by_bom), boxed_io.set_encoding_by_bom, reader.read
reader.close
