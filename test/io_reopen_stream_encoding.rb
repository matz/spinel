require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_reopen_enc_#{$$}")
File.write(path, "abc")
begin
  ["r", "rb"].each do |mode|
    [nil, "UTF-8", "ASCII-8BIT"].each do |encoding|
      dest = File.open(File::NULL, "r")
      dest.binmode
      source = File.open(path, mode)
      source.set_encoding(encoding) if encoding
      dest.reopen(source)
      source.close
      GC.start
      p [dest.binmode?, dest.external_encoding.name, dest.read.encoding.name]
      dest.close
    end
  end
  dest = File.open(File::NULL, "r")
  dest.set_encoding("ASCII-8BIT")
  source = File.open(path, "r")
  dest.reopen(source)
  p dest.external_encoding.name
  source.binmode
  dest.reopen(source)
  p dest.binmode?, dest.external_encoding.name
  source.close
  dest.close
ensure
  File.delete(path)
end
