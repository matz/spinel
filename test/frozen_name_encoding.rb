# A mutable name copy can retain US-ASCII or take a new encoding.
class Label; end
def force(s, enc) = s.dup.force_encoding(enc)
name = Label.name
p (-name.encode("UTF-8")).equal?("Label")
p (-name.encode).equal?(name)
p (-name.dup.force_encoding("US-ASCII")).equal?(name)
p (-force(name, Encoding::US_ASCII)).equal?(name)
p (-force(name, "UTF-8")).equal?("Label")
p (-"Label".encode("US-ASCII")).equal?(name)
p (-name.dup.encode!("UTF-8")).equal?("Label")
p (-String.new(name, encoding: "UTF-8")).equal?("Label")

# ASCII-only appends leave the name encoding in place. A high byte
# takes the operand's encoding in both single and multi-argument concat.
def append(s, t) = s << t
copy = name.dup
copy << "é"
p (-copy).equal?("Labelé")
p (-append(+name, "é")).equal?("Labelé")
p (-append(name.dup, "x")).equal?(:Labelx.name)
p (-name.dup.concat("a", "é")).equal?("Labelaé")
p (-name.dup.concat("a", "b")).equal?(:Labelab.name)

# Same-encoding copies preserve even invalid bytes until replacement is requested.
s = "\xC3\xA9".dup.force_encoding("US-ASCII")
p s.encode.bytes
p s.encode.equal?(s)
p s.encode("US-ASCII").bytes
p s.encode("US-ASCII", invalid: :replace).bytes
p s.encode("US-ASCII", invalid: :replace, replace: "x").bytes
p (-s.encode).equal?(-s)
p (-s.encode).equal?(-"é")
