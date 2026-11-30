# IO#external_encoding answers what set_encoding chose; else, for a handle
# that reads, ASCII-8BIT in binmode and Encoding.default_external otherwise;
# and nil for one that only writes. A handle held boxed answers the same.
p $stdin.external_encoding, $stdout.external_encoding, $stderr.external_encoding
r, w = IO.pipe
p r.external_encoding, w.external_encoding
r.binmode
p r.external_encoding
r.set_encoding("UTF-8")
p r.external_encoding
w.set_encoding(Encoding::BINARY)
p w.external_encoding
io = [1, $stdin][ARGV.size + 1]
p io.external_encoding
p io.external_encoding || Encoding.default_external
out = [1, $stdout][ARGV.size + 1]
p out.external_encoding
File.open(__FILE__) { |f| p f.external_encoding }
File.open(__FILE__, "rb") { |f| p f.external_encoding }
File.open(__FILE__, "r:ASCII-8BIT") { |f| p f.external_encoding }
