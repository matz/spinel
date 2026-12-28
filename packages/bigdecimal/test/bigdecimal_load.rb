require "bigdecimal"

class MyStr < String
  def to_str = "18:2.0"
end

class MyStrOverrides < String
  def to_str = "18:2.0"
  def is_a?(c) = false
  def include?(_) = true
  def bytesize = 0
  def getbyte(_) = 65
  def byteslice(*_) = "999"
end

class MyStrRaising < String
  def to_str = raise("to_str called on String subclass")
end

class GoodToStr
  def to_str = "18:1.5"
end

class GoodToStrSub
  def to_str = MyStrOverrides.new("18:1.5")
end

class PrivToStr
  private
  def to_str = "18:1.5"
end

class PrivBrokenToStr
  private
  def to_str = 123
end

class BasicPlain < BasicObject
end

class BasicWithToStr < BasicObject
  def to_str = "18:1.5"
end

class BasicPrivToStr < BasicObject
  private
  def to_str = "18:1.5"
end

class BasicBrokenToStr < BasicObject
  def to_str = 123
end

class BrokenBasicReturn
  def to_str = BasicPlain.new
end

class FakeIsAString
  def is_a?(c) = true
  def respond_to?(*_) = false
  def class = String
end

class BrokenText
  def to_str = nil
end

class BrokenInt
  def to_str = 123
end

class BrokenTrue
  def to_str = true
end

class BrokenFalse
  def to_str = false
end

class NoToStr
end

class OddObj
  def ==(other) = true
end

def check(label)
  v = yield
  puts "#{label}: #{v}"
rescue ArgumentError, TypeError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

check("MyStr") { BigDecimal._load(MyStr.new("18:1.5")) }
check("MyStrOverrides") { BigDecimal._load(MyStrOverrides.new("18:1.5")) }
check("MyStrRaising") { BigDecimal._load(MyStrRaising.new("18:1.5")) }
check("GoodToStr") { BigDecimal._load(GoodToStr.new) }
check("GoodToStrSub") { BigDecimal._load(GoodToStrSub.new) }
check("PrivToStr") { BigDecimal._load(PrivToStr.new) }
check("PrivBrokenToStr") { BigDecimal._load(PrivBrokenToStr.new) }
check("BasicPlain") { BigDecimal._load(BasicPlain.new) }
check("BasicWithToStr") { BigDecimal._load(BasicWithToStr.new) }
check("BasicPrivToStr") { BigDecimal._load(BasicPrivToStr.new) }
check("BasicBrokenToStr") { BigDecimal._load(BasicBrokenToStr.new) }
check("BrokenBasicReturn") { BigDecimal._load(BrokenBasicReturn.new) }
check("FakeIsAString") { BigDecimal._load(FakeIsAString.new) }

check("BrokenText") { BigDecimal._load(BrokenText.new) }
check("BrokenInt") { BigDecimal._load(BrokenInt.new) }
check("BrokenTrue") { BigDecimal._load(BrokenTrue.new) }
check("BrokenFalse") { BigDecimal._load(BrokenFalse.new) }
check("NoToStr") { BigDecimal._load(NoToStr.new) }
check("OddObj") { BigDecimal._load(OddObj.new) }
check("nil") { BigDecimal._load(nil) }
check("true") { BigDecimal._load(true) }
check("false") { BigDecimal._load(false) }
check("42") { BigDecimal._load(42) }
check("Object") { BigDecimal._load(Object.new) }
check("Symbol") { BigDecimal._load(:a) }
check("Hash") { BigDecimal._load({}) }

[
  "18", "0", "", ":", "18:", ":1.5", "0:1.5", "18:0.15e1",
  "1.5", " 18:1.5", "18a:1.5", "18\n", "18\n:1.5", "18:x",
  "\xFF:1.5".b
].each do |s|
  check(s.inspect) { BigDecimal._load(s) }
end

[
  "\0:1.5", "1\0:1.5", "18:1\0.5", "18:\0" + "1.5",
  "\0", "abc\0", "18\0", "\xFF\0".b
].each do |s|
  check(s.inspect) { BigDecimal._load(s) }
end

check("Marshal") { Marshal.load(Marshal.dump(BigDecimal("-123.456"))) }
