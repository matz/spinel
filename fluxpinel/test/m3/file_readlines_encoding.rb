# File.readlines takes the keywords of the encoding, as File.read does
require "tempfile"
Tempfile.create("lines") do |f|
  f.write("a\u00e9\nb\n")
  f.flush
  p File.readlines(f.path, encoding: "UTF-8")
  p IO.readlines(f.path, encoding: "UTF-8", chomp: true)
  p File.readlines(f.path, mode: "r", chomp: true)
  [{ mode: "rb" }, { encoding: "BINARY" }, { binmode: true }, { external_encoding: Encoding::BINARY }].each do |kw|
    lines = File.readlines(f.path, **kw)
    p lines, lines.map { |l| l.encoding == Encoding::BINARY }
  end
end
