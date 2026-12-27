# String#encode with fallback:, which gives the text for each character that
# the destination encoding lacks
def t(name)
  r = yield
  puts "#{name}: #{r.inspect}"
rescue Exception => e
  puts "#{name}: #{e.class}: #{e.message}"
end
s = "aéb€"
f = ->(c) { "&#x#{c.ord.to_s(16)};" }
no = ->(c) { raise "asked for #{c}" }
t("proc") { s.encode("US-ASCII", fallback: f) }
t("source") { s.b.encode("US-ASCII", "UTF-8", fallback: f) }
t("source nil") { s.encode("US-ASCII", nil, fallback: f) }
t("binary") { s.encode("BINARY", fallback: ->(c) { c.b }) == s.b }
t("from binary") { "a\xE9b".b.encode("UTF-8", fallback: ->(c) { "é#{c.bytes}#{c.encoding == Encoding::BINARY}" }) }
t("same") { [s.encode("UTF-8", fallback: no), s.encode("UTF-8", "UTF-8", fallback: no), s.encode(fallback: no)] }
t("fits") { ["abc".encode("US-ASCII", fallback: no), "".encode("US-ASCII", fallback: no)] }
t("adjacent") { "éé€".encode("US-ASCII", fallback: f) }
t("empty") { s.encode("US-ASCII", fallback: ->(c) { "" }) }
t("NUL") { "é\0é".encode("US-ASCII", fallback: ->(c) { "\0k" }).bytes }
def name_of(c) = "<#{c.bytesize}>"
t("method") { s.encode("US-ASCII", fallback: method(:name_of)) }
t("symbol proc") { s.encode("US-ASCII", fallback: :dump.to_proc) }

t("hash") { s.encode("US-ASCII", fallback: { "é" => "e", "€" => "E" }) }
t("hash miss") { s.encode("US-ASCII", fallback: { "é" => "e" }) }
t("hash default") { s.encode("US-ASCII", fallback: Hash.new("?!")) }
t("hash block") { s.encode("US-ASCII", fallback: Hash.new { |h, k| h[k] = "u#{k.ord}" }) }
class Other < Hash; def [](c) = "other"; end
t("hash subclass") { s.encode("US-ASCII", fallback: Other.new) }
class Table; def [](c) = "[#{c.ord}]"; end
t("object") { s.encode("US-ASCII", fallback: Table.new) }
class Hidden; private def [](c) = "x"; end
t("private []") { s.encode("US-ASCII", fallback: Hidden.new) }
class Missing
  def respond_to_missing?(n, all = false) = n == :[]
  def method_missing(n, *a) = "#{n}#{a.size}"
end
t("missing []") { s.encode("US-ASCII", fallback: Missing.new) }
t("no []") { s.encode("US-ASCII", fallback: Object.new) }
t("nil") { s.encode("US-ASCII", fallback: nil) }
t("false") { s.encode("US-ASCII", fallback: false) }

t("gives nil") { s.encode("US-ASCII", fallback: ->(c) { nil }) }
t("gives nil, binary") { "a\xE9".b.encode("US-ASCII", fallback: ->(c) { nil }) }
t("gives Integer") { s.encode("US-ASCII", fallback: ->(c) { 5 }) }
t("gives false") { s.encode("US-ASCII", fallback: ->(c) { false }) }
class Text; def to_str = "ts"; end
t("gives to_str") { s.encode("US-ASCII", fallback: ->(c) { Text.new }) }
t("does not fit") { s.encode("US-ASCII", fallback: ->(c) { "ü" }) }
t("does not fit, binary") { s.encode("US-ASCII", fallback: ->(c) { "\xFF".b }) }
t("does not fit, UTF-8") { "\xE9".b.encode("UTF-8", fallback: ->(c) { "é".b }) }
t("raises") { s.encode("US-ASCII", fallback: ->(c) { raise IndexError, "mine" }) }
t("throws") { catch(:k) { s.encode("US-ASCII", fallback: ->(c) { throw :k, 3 }) } }
def leaves(s) = s.encode("US-ASCII", fallback: proc { |c| return c })
t("returns") { leaves(s) }
t("in itself") { "éa".encode("US-ASCII", fallback: ->(c) { "€#{c}".encode("US-ASCII", fallback: f) }) }

t("undef") { s.encode("US-ASCII", fallback: no, undef: :replace) }
t("undef nil") { s.encode("US-ASCII", fallback: f, undef: nil) }
t("replace") { s.encode("US-ASCII", fallback: no, replace: "*") }
t("wrong option") { s.encode("US-ASCII", fallback: no, invalid: :x) }
t("invalid") { "é\xFFa".encode("US-ASCII", fallback: f) }
t("incomplete") { "é\xE2\x82".encode("US-ASCII", fallback: f) }
t("cut short") { "é\xE2\x82z".encode("US-ASCII", fallback: f) }
t("invalid replaced") { "é\xE2\x82zé\xFF".encode("US-ASCII", fallback: f, invalid: :replace) }
t("invalid with replace") { "é\xE2\x82zé\xFF".encode("US-ASCII", fallback: f, invalid: :replace, replace: "<>") }
class Name
  def initialize(s) = @s = s
  def to_str = (print "to_str "; @s)
end
t("names") { "é".encode(Name.new("US-ASCII"), Name.new("UTF-8"), fallback: f) }
t("no such encoding") { "é".encode("nope", fallback: no) }

t("encode!") { x = +"aé"; y = x.encode!("US-ASCII", fallback: f); [x, x.equal?(y)] }
x = +"aé"
t("encode! raises") { x.encode!("US-ASCII", fallback: ->(c) { raise "z" }) }
t("encode! throws") { catch(:k) { x.encode!("US-ASCII", fallback: ->(c) { throw :k, x }) } }
t("encode! frozen") { "aé".freeze.encode!("US-ASCII", fallback: no) }
t("encode! freezes") { x.encode!("US-ASCII", fallback: ->(c) { x.freeze; "-" }) }
t("still") { x }
t("changed") { y = +"aéb€c"; y.encode("US-ASCII", fallback: ->(c) { y << "zz" * 50; "-" }) }
t("cleared") { y = +"aéb"; y.encode("US-ASCII", fallback: ->(c) { y.clear; nil }) }
t("long") { ("é" * 3000 + "z").encode("US-ASCII", fallback: ->(c) { "ab" }).then { |r| [r.size, r[-3..]] } }
begin
  s.encode("US-ASCII", fallback: {})
rescue Encoding::UndefinedConversionError => e
  p e.error_char, e.source_encoding_name, e.destination_encoding_name
end
