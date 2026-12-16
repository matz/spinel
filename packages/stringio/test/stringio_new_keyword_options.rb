# StringIO.new's keyword options (mode:, flags:, binmode:, and the ones
# CRuby leaves without effect), a binary mode's encoding for reads, and a
# BINARY stream's write at the end of a UTF-8 String, as CRuby's

require 'stringio'
def t(s)
  [s.read.encoding, s.external_encoding, (s.write("x") rescue $!.class)]
rescue => e
  [e.class, e.message]
end
def str = +"qé"
p t(StringIO.new(str, "rb"))
p t(StringIO.new(str, mode: "rb"))
p t(StringIO.new(str, binmode: true))
p t(StringIO.new(str, "r", binmode: true))
p t(StringIO.new(str, encoding: "ASCII-8BIT"))
p t(StringIO.new(str, external_encoding: "ASCII-8BIT"))
p t(StringIO.new(str, mode: "r:ASCII-8BIT"))
p t(StringIO.new(str, mode: "r", encoding: "BINARY"))
p t(StringIO.new(str, mode: IO::RDONLY))
p t(StringIO.new(str, flags: IO::RDONLY))
p((StringIO.new(str, "r", mode: "r") rescue [$!.class, $!.message]))
p t(StringIO.new(str, mode: "a"))
p t(StringIO.new(str, textmode: true))
p t(StringIO.new(str, mode: "r", foo: 1))
p t(StringIO.new(str, mode: "w+"))
w = StringIO.new(+"ab", mode: "a")
w.write("cd")
p w.string
x = StringIO.new(+"abc", IO::RDONLY, binmode: true)
p x.read.encoding
y = StringIO.new(+"abc", mode: "w")
p y.string
a = +"qé"; s = StringIO.new(a, "rb"); p [a.encoding, s.string.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, "r+b"); p [a.encoding, s.string.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, "r:ASCII-8BIT"); p [a.encoding, s.string.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, "r:BINARY"); p [a.encoding, s.string.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, "r:UTF-8"); p [a.encoding, s.string.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, "r", binmode: true); p [a.encoding, s.string.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, "r+"); s.binmode; p [a.encoding, s.string.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, "wb"); s.write("é"); p [a.encoding, s.string.encoding, a]
%w[rb r+b wb w+b ab a+b].each do |m|
  a = +"qé"; s = StringIO.new(a, m); e0 = a.encoding
  s.write("z") rescue nil
  p [m, e0, a.encoding, s.external_encoding]
end
a = +"qé"; s = StringIO.new(a, IO::RDWR, binmode: true); p [a.encoding, s.read.encoding]
a = +"qé"; s = StringIO.new(a, IO::WRONLY|IO::TRUNC, binmode: true); p [a.encoding]
a = +"qé"; s = StringIO.new(a, "ab"); r = (s.write("é") rescue $!.class); p [r, a.encoding, a.bytesize]
a = +"qz"; s = StringIO.new(a, "ab"); r = (s.write("é") rescue $!.class); p [r, a.encoding]
a = +"qz"; s = StringIO.new(a, "ab"); r = (s.write("z") rescue $!.class); p [r, a.encoding]
a = +"qz"; s = StringIO.new(a, "r+b"); r = (s.write("é") rescue $!.class); p [r, a.encoding]
a = +"qz"; s = StringIO.new(a, "r+b"); s.read; r = (s.write("é") rescue $!.class); p [r, a.encoding]
a = +"qé"; s = StringIO.new(a, "r+b"); s.read; r = (s.write("é".b) rescue $!.class); p [r, a.encoding]
a = +""; s = StringIO.new(a, "wb"); r = (s.write("é".b) rescue $!.class); p [r, a.encoding]
a = +"qé"; s = StringIO.new(a, "ab"); r = (s.write("é") rescue $!.message); p [r, a.encoding, a.bytesize]
a = +"qz"; s = StringIO.new(a, "a"); r = (s.write("\xff".b) rescue $!.message); p [r, a.encoding]
a = +"qé"; s = StringIO.new(a, "a"); r = (s.write("\xff".b) rescue $!.message); p [r, a.encoding]
a = +"qz"; s = StringIO.new(a); r = (s.write("\xff".b) rescue $!.message); p [r, a.encoding]
class Buf < StringIO
  def initialize(s) = super(s, mode: "r")
end
class Buf2 < StringIO
  def initialize(s) = super(s, "r", binmode: true)
end
b = Buf.new(+"hié")
p [b.read, (b.write("x") rescue $!.class)]
b2 = Buf2.new(+"hié")
p b2.read.encoding
