# A name written into a message or a table of the generated C may hold a
# quote, a newline or a backslash (define_method, a Symbol passed to send, a
# Struct member). Most raises wrote it as it stood: the C did not compile, or
# lost the backslash.
class C
  define_method(:"pr\"i\nv") { 5 }
  private :"pr\"i\nv"
  define_method(:"pro\\t") { 6 }
  protected :"pro\\t"
  define_method(:"gone\n") { |v| v }
  undef_method :"gone\n"
  define_method(:"up\"") { super() }
  define_singleton_method(:"c\"p") { 7 }
  private_class_method :"c\"p"
end

def said
  yield
rescue NameError, ArgumentError => e
  p e.class, e.message
end

said { C.new.public_send(:"pr\"i\nv") }
said { C.new.public_send(:"pro\\t") }
said { C.new.send(:"gone\n", 1) }
said { C.new.send(:"up\"") }
said { C.public_send(:"c\"p") }
begin; send(:"no\"ne"); rescue NoMethodError => e; p e.message; end
p C.new.send(:"pr\"i\nv")

# an anonymous class, and a name longer than any buffer
k = Class.new do
  define_method(:"ééééééééééééééééééééééééééééééééééééééééééééééééééééééé\"") { 1 }
  private :"ééééééééééééééééééééééééééééééééééééééééééééééééééééééé\""
end
begin
  k.new.public_send(:"ééééééééééééééééééééééééééééééééééééééééééééééééééééééé\"")
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "0x")
end

said { Object.const_get("a\"b") }
said { C.const_get(:"l\nz") }

# a Struct member is shown as the Symbol it is
S = Struct.new(:"a\"b", :ok, :"q?")
s = S.new(1, 2, 3)
p s, s.to_h, s.members

# Hash.new names its unknown keywords as #inspect writes them, a String key too
said { Hash.new("q\"z": 1) }
said { Hash.new("a b": 1, "l\nz": 2, capacity: 3) }
said { Hash.new("s" => 1) }
said { Hash.new("capacity" => 1) }
said { Hash.new(1, "a\\b" => 1, c: 2) }
said { Hash.new(aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa: 1,
                bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb: 2,
                cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc: 3,
                dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd: 4) }
p Hash.new({ "s" => 1 })[:x]

# an uncaught Symbol is inspected
[:plain, :"q\"\n", :"a b", :ok?].each do |tag|
  throw tag
rescue UncaughtThrowError => e
  p e.message, e.tag
end

# const_get takes no name with a character no constant has
said { Object.const_get("A\"b") }
said { C.const_get(:"L\nz", false) }

# a class known only at run time, a private and an undefined name
class D; end
[C, D].each { |c| said { c.public_send(:"c\"p") } }

# a Data member not given, and one with a control character or an accent
E = Data.define(:"a\"b", :"c\u0001", :é)
said { E.new("c\u0001": 1, é: 2) }
p E.new("a\"b": 1, "c\u0001": 2, é: 3)

# a key gathered by **
class K
  def rest(a: 1, **o) = [a, o]
end
p K.new.rest("x\"y\\": 1), K.new.rest("l\nz": 2, a: 3)

# a String key's control character is Unicode, a plain Symbol's a byte
said { Hash.new("s\u0001" => 1, "t\u0001": 2, "é\u0001": 3) }

# A keyword super that leaves out a member, and the forms with no literal keyword
class LeavesOut < Data.define(:"b c", :x)
  def initialize(x:) = super(x: x)
end
begin; LeavesOut.new(x: 1); rescue ArgumentError => e; puts e.message; end
class AddsOne < Data.define(:x)
  def initialize(x:) = super(x: x, "n m": 1)
end
begin; AddsOne.new(x: 1); rescue ArgumentError => e; puts e.message; end
Spaced = Data.define(:"b c", :"q\"r", :é)
some = { é: 1 }
none = []
[-> { Spaced.new(1) }, -> { Spaced.new }, -> { Spaced[1] }, -> { Spaced.new(*none) }, -> { Spaced.new(**some) }].each do |make|
  make.call
rescue ArgumentError => e
  puts e.message
end

# A long name on a class held in a variable
class Long
  def self.名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前(a) = a
end
class Longer < Long
  def self.名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前(a) = a + 1
end
class Lacks; end
def long(k) = k.名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前名前(1)
begin; p long(Long), long(Longer); long(Lacks); rescue NoMethodError => e; puts e.message; end

# A name with a % is no format
class Percent
  def self.%(a) = a
  define_singleton_method(:"a%s%s") { |a| a }
end
class Percent2 < Percent
  def self.%(a) = a + 1
end
def percent(k) = k % 3
def percent_s(k) = k.send(:"a%s%s", 1)
begin; p percent(Percent), percent(Percent2); percent(Lacks); rescue NoMethodError => e; puts e.message; end
begin; p percent_s(Percent), percent_s(Percent2); percent_s(Lacks); rescue NoMethodError => e; puts e.message; end
begin; Lacks.singleton_class.const_get("Nope%s%d"); rescue NameError => e; puts e.message; end

# The rest: an interpolated Hash.new, a key given twice, a scoped name, no ivar's name
begin; p "#{Hash.new("a" => 1)}"; rescue ArgumentError => e; puts e.message; end
begin; p "#{Hash.new(a: 1)}"; rescue ArgumentError => e; puts e.message; end
begin; Hash.new("a" => 1, "a" => 2, a: 3); rescue ArgumentError => e; puts e.message; end
module Outer; module Inner; end; end
begin; Outer.const_get("Inner::Z\"q"); rescue NameError => e; puts e.message; end
begin; Outer.const_get("Inner::z"); rescue NameError => e; puts e.message; end
begin; Lacks.new.remove_instance_variable("a\"b"); rescue NameError => e; puts e.message; end
class Computed
  def initialize(n) = instance_variable_set(n, 2)
end
begin; Computed.new("@q").remove_instance_variable("@a\"b"); rescue NameError => e; puts e.message; end

# The special globals' names are shown bare, as Symbol#inspect shows them; no other name after a $ is
p Struct.new(:"$1").new(1), Struct.new(:"$!").new(1), Struct.new(:"$-w").new(1), Struct.new(:"$12").new(1), Struct.new(:"$\\").new(1)
p Struct.new(:"$abc").new(1), Struct.new(:"$1a").new(1), Struct.new(:"@@b").new(1)
p Data.define(:"$1").new(1)
begin; Data.define(:"$1").new; rescue ArgumentError => e; puts e.message; end
def keywords(a: 1) = a
begin; keywords("$1": 2, "$!": 3, "$-w": 4, "$\\": 6, "$9x": 1, "": 5); rescue ArgumentError => e; puts e.message; end
begin; Lacks.new.send(:"a??-b"); rescue NoMethodError => e; puts e.message; end
