# spinel: not-cruby
# A stream may hold a value of another class for an instance variable than the
# program gives it. CRuby takes any; the variable's type is fixed here, so
# Marshal.load raises instead of changing the value.
class Dog
  attr_accessor :name
  def initialize(name) = @name = name
end
class Puppy < Dog; end
class Pages < Array; end
class Count; attr_reader :v; def initialize(v) = @v = v; end
class Ratio; attr_reader :v; def initialize(v) = @v = v; end
class Word; attr_reader :v; def initialize(v) = @v = v; end
class Name; attr_reader :v; def initialize(v) = @v = v; end
class Flag; attr_reader :v; def initialize(v) = @v = v; end
class List; attr_reader :v; def initialize(v) = @v = v; end
class Table; attr_reader :v; def initialize(v) = @v = v; end
class Owner; attr_reader :v; def initialize(v) = @v = v; end
class Kennel; attr_reader :v; def initialize(v) = @v = v; end
class Book; attr_reader :v; def initialize(v) = @v = v; end
Point = Struct.new(:x)

def round(o) = Marshal.load(Marshal.dump(o))

# what the program dumps loads
p round(Count.new(1)).v, round(Ratio.new(1.5)).v, round(Word.new("s")).v, round(Name.new(:q)).v
p round(Flag.new(true)).v, round(List.new([1])).v, round(Table.new({a: 1})).v, round(Point.new(3)).x
p round(Owner.new(Dog.new("d"))).v.name, round(Owner.new(Puppy.new("p"))).v.class
p round(Kennel.new(Dog.new("e"))).v.name
pages = Pages.new
pages << 1
p round(Book.new(pages)).v.class

def try(cls, value)
  v = Marshal.load("\x04\bo:#{(cls.size + 5).chr}#{cls}\x06:\a@v#{value}".b)
  puts "#{cls}: loaded #{v.class}"
  v
rescue TypeError => e
  puts "#{cls}: #{e.message}"
end

str = "\"\x06z"
ary = "[\x06i\x06"
try("Ratio", "i\x06")
try("Word", "i\x06")
try("Word", "0")
try("Name", str)
p try("Name", "0").v
try("Flag", "0")
try("Flag", "i\x06")
try("List", str)
try("Table", ary)
try("Kennel", str)
try("Kennel", ary)
try("Kennel", "o:\nCount\x00")
try("Kennel", "0")
try("Book", ary)

# an Integer's variable may hold any value with --int-overflow=promote: refused, or kept as it is
def whole(record, want)
  got = yield Marshal.load("\x04\b#{record}".b)
  puts got == want ? "refused or kept" : "changed to #{got}"
rescue TypeError
  puts "refused or kept"
end
count = "o:\nCount\x06:\a@v"
whole(count + "T", "true") { |o| o.v.inspect }
whole(count + "0", "nil") { |o| o.v.inspect }
whole(count + str, "\"z\"") { |o| o.v.inspect }
whole(count + "f\b2.5", "2.5") { |o| o.v.inspect }
whole("S:\nPoint\x06:\x06xT", "true") { |o| o.x.inspect }
