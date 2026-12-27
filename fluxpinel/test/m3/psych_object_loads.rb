# The tags of objects, as a load of each kind reads them, and the classes
# that safe_load and safe_dump permit.
require "yaml"
require "stringio"

Pt = Struct.new(:x, :y)
Co = Data.define(:lat)
class Pn; attr_accessor :a; end
class Hs < Hash; end
class Ar < Array; end
class St < String; end
class Er < StandardError; end

ALL = [Symbol, Time, Date, DateTime, Range, Regexp, Rational, Complex, Pt, Co, Pn, Hs, Ar, St, Er, Object, Struct,
       Data, Exception, Class, Psych::Omap, Psych::Set, "Encoding", "Nope", "No::Pe"]
def try
  r = yield
  ivars = r.instance_variables unless r.is_a?(Date) || r.is_a?(Encoding)
  puts "#{r.class} #{r.is_a?(Pn) ? r.a.inspect : r.inspect[/\A[^@]*/]} #{ivars}".gsub(/0x\h+/, "XX")
rescue Psych::Exception, ArgumentError, TypeError, NameError => e
  puts "#{e.class}: #{e.message.lines.first}"
end

# psych 5.3.1 loads these without a permitted class and 5.5.5 refuses them
loose = ["!!omap [b: 1, c: 2]", "!ruby/encoding UTF-8"]
[
  "!ruby/regexp /x/i", "!ruby/range 1..2", "!ruby/range a...c", "!ruby/range {begin: 1, end: 5, excl: true}",
  "!ruby/class String", "!ruby/class 'Pn'", "!ruby/module Kernel", "!ruby/object {}", "!ruby/object:Pn {a: 1}",
  "!ruby/object:Pn\n  a: &x [1]\n", "!ruby/object:Nope {}", "!ruby/object:No::Pe {}", "!ruby/struct {b: 1, c: x}",
  "!ruby/struct:Pt {x: 1, y: 2}", "!ruby/struct:Pt\n  x: 1\n  '@iv': 2\n", "!ruby/data:Co {lat: 5}",
  "!ruby/data {q: 5}", "!ruby/data:Co {}", "!ruby/exception {message: m}", "!ruby/exception:Er\n  message: m\n  k: 1\n",
  "!ruby/array:Ar [1, 2]", "!ruby/array:Ar {internal: [1], ivars: {'@z': 2}}", "!ruby/hash:Hs {a: 1}",
  "!map:Hs {a: 1}", "!ruby/hash-with-ivars:Hs\n  elements: {a: 1}\n  ivars: {'@z': 2}\n", "!ruby/string:St x",
  "!ruby/string:St {str: x, '@z': 1}", "!str:St x", "!ruby/object:Complex 1+2i", "!ruby/object:Rational 1/3",
  "!ruby/object:Rational {numerator: 1, denominator: 3}", "!ruby/object:Complex {real: 1, image: 2}",
  "!ruby/object:DateTime 2024-01-02 03:04:05.5 +02:00", "2024-01-02", "2024-01-02 03:04:05 Z", "!!set {x: , y: }",
  "!!omap [b: 1, c: 2]", "!!omap {b: 1}", "!ruby/sym x", "!ruby/symbol 'a b'", "!ruby/encoding UTF-8",
  "!ruby/object:Hash {b: 1}", "!unknown {b: 1}", "!binary aGk="
].each do |s|
  puts s.inspect
  try { Psych.safe_load("a: #{s}") } unless loose.include?(s)
  try { Psych.safe_load("a: #{s}", permitted_classes: ALL)["a"] }
  try { Psych.unsafe_load("a: #{s}")["a"] }
end

try { Psych.safe_load(Psych.dump(DateTime.new(2024, 1, 2)), permitted_classes: [DateTime]) }
try { Psych.safe_load("!ruby/object:BigDecimal 9:0.15e1") }
p Psych.safe_load("!ruby/object:BigDecimal 9:0.15e1", permitted_classes: ["BigDecimal"]).to_s
try { Psych.unsafe_load("!ruby/object:BigDecimal 1.5") }
["foo", "1..", "..2"].each { |text| try { Psych.unsafe_load("!ruby/range #{text}") } }
try { Psych.unsafe_load("!!str {}") }

# anchors and aliases
try { Psych.safe_load("a: &x !ruby/object:Pn {a: 1}\nb: *x\n", permitted_classes: ["Pn"]) }
r = Psych.safe_load("a: &x !ruby/object:Pn {a: 1}\nb: *x\n", permitted_classes: ["Pn"], aliases: true)
p r["a"].equal?(r["b"])
try { Psych.unsafe_load("b: *y") }
try { Psych.unsafe_load("a: &x\nb: *x\nc: &x 2\nd: *x\n&k e: *k\n") }
try { Psych.unsafe_load("d: &d {a: 1, b: 2}\ne:\n  <<: *d\n  b: 3\nf:\n  <<: [*d, {a: 5, c: 6}]\n") }
try { Psych.unsafe_load("a: !ruby/object:Pn {a: {b: c}}", symbolize_names: true) }
r = Psych.unsafe_load("a: !ruby/array:Ar [x, !ruby/class Pn]", freeze: true)
p r.frozen?, r["a"].frozen?, r["a"][0].frozen?

Psych.add_builtin_type("up") { |type, v| [type, v] }
Psych.add_domain_type("example.com,2002", "dom") { |_, v| v.keys }
p Psych.unsafe_load("a: !!up x"), Psych.unsafe_load("a: !dom {q: 1}")
Psych.domain_types.clear

# safe_dump
x = [1]
pn = Pn.new
[-> { Psych.safe_dump([1, 1.5, "a", nil, true, { "a" => [] }]) }, -> { Psych.safe_dump(:a) },
 -> { Psych.safe_dump({ a: 1 }, permitted_symbols: [:a]) }, -> { Psych.safe_dump({ a: :b }, permitted_symbols: [:a]) },
 -> { Psych.safe_dump({ a: :b }, permitted_classes: [Symbol]) }, -> { Psych.safe_dump([x, x]) },
 -> { Psych.safe_dump([x, x], aliases: true) }, -> { Psych.safe_dump(1..2) }, -> { Psych.safe_dump(pn) },
 -> { Psych.safe_dump(1..2, permitted_classes: [Range]) }, -> { Psych.safe_dump(pn, permitted_classes: [Pn]) },
 -> { Psych.safe_dump(Hs[1, 2]) }, -> { Psych.safe_dump({ a: { b: 1 } }, stringify_names: true) },
 -> { Psych.safe_dump(Time.at(0).utc) }].each do |f|
  puts f.call
rescue Psych::Exception => e
  puts "#{e.class}: #{e.message}"
end

# the options of a dump
long = { "k" => ["word " * 30, "a: b"], "n" => { "m" => "l1\nl2\n" }, "o" => " x\n\ny  z\n\n" }
puts Psych.dump(long, line_width: 40), Psych.dump(long, line_width: -1), Psych.dump(long, indentation: 4)
puts Psych.dump(long, header: true), Psych.dump([1], version: "1.1"), Psych.dump({ a: 1 }, stringify_names: true)
begin
  Psych.dump(1, line_width: -2)
rescue ArgumentError => e
  puts e.message
end
io = StringIO.new
p Psych.dump(1..2, io).equal?(io), io.string
[[], 1, nil, :a].each { |x| begin; Psych.load(x); rescue TypeError => e; puts e.message; end }
p Psych.load_stream("--- !ruby/range 1..2\n--- &a [1, *a]\n--- x\n").size, Psych.load_stream("")
Psych.load_stream("--- !ruby/sym a\n--- &x [*x]\n") { |x| p x }
begin
  Psych.safe_load_stream("--- !ruby/range 1..2\n")
rescue Psych::DisallowedClass => e
  puts e.message
end

# The parser checks the input one reader window at a time.
begin
  Psych.safe_load("a: &x \xff", filename: "input.yml")
rescue Psych::SyntaxError => e
  p [e.file, e.line, e.column, e.offset, e.problem]
end
p Psych.safe_load("--- &x ok\n...\n#" + "x" * 20000 + "\n---\na: \xff")

module Included
  class Inner; end
end
Object.include(Included)
try { Psych.unsafe_load("!ruby/class Inner") }
