# String#encode with no encoding goes to Encoding.default_internal, bad bytes
# and characters it has none for replaced; with none set the String stays.
def show(label)
  r = begin
    s = yield
    [s.b, s.encoding, s.valid_encoding?]
  rescue Exception => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect}"
end
["US-ASCII", "UTF-8", "ASCII-8BIT", nil].each do |internal|
  Encoding.default_internal = internal
  p internal
  show("explicit") { "é".encode("UTF-8") }
  show("plain") { "é€".encode }
  show("bad") { "a\xFFb".encode }
  show("bytes") { "a\xFFb".b.encode }
  show("invalid nil") { "a\xFFb".encode(invalid: nil) }
  show("replace") { "a\xFFb".encode(invalid: :replace, replace: "!") }
  show("undef") { "a€".encode(undef: :replace) }
end
Encoding.default_internal = nil

def conv(x) = x.encode
def enc(x) = x.encoding
Encoding.default_internal = "US-ASCII"
x = ["é", 1].first
r = conv(x)
p r.bytes, enc([r, 1].first)
s = "abc".dup
s.encode!
p s.encoding
Encoding.default_internal = nil
