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

# ...a socket reads binary, a closed handle answers the default external, and
# US-ASCII keeps its name
require "socket"
a, b = UNIXSocket.pair
p a.external_encoding
a.close; b.close
r, w = IO.pipe
r.close; w.close
p r.external_encoding, w.external_encoding
r, w = IO.pipe
r.set_encoding("US-ASCII")
p r.external_encoding
File.open(__FILE__, "r:US-ASCII") { |f| p f.external_encoding }
File.open(__FILE__, encoding: "US-ASCII") { |f| p f.external_encoding }

# ...and what a handle was given before it closed stays: set_encoding,
# binmode, a "b" mode, a socket's kind
r, w = IO.pipe
r.set_encoding("ASCII-8BIT"); r.close
p r.external_encoding
r, w = IO.pipe
r.set_encoding("US-ASCII"); r.close
p r.external_encoding
r, w = IO.pipe
r.binmode; r.close
p r.external_encoding
f = File.open(__FILE__, "rb"); f.close
p f.external_encoding
a, b = UNIXSocket.pair; a.close
p a.external_encoding
w2 = File.open("/dev/null", "w"); w2.set_encoding("ASCII-8BIT"); w2.close
p w2.external_encoding
