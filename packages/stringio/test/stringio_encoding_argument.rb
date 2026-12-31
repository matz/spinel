require "stringio"

class EncodingName
  def to_str = "BINARY"
end

class BadName
  def to_str = 1
end

io = StringIO.new(nil)
p io.external_encoding
p io.set_encoding("UTF-8").external_encoding
io = StringIO.new(+"abc")
[EncodingName.new, BadName.new, Encoding::UTF_8, :binary, 1, "ASCII-8BIT:UTF-8"].each do |name|
  begin
    io.set_encoding(name)
    p io.external_encoding, io.string.encoding
  rescue TypeError => e
    puts e.message
  end
end

$VERBOSE = nil
Encoding.default_external = Encoding::BINARY
p io.set_encoding(nil).external_encoding
