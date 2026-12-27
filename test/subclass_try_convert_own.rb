# a try_convert of the program's own, beside String subclasses without one
class Text < String; end
class Mine < String
  def self.try_convert(x) = "mine"
end
class Sub < Mine; end
class Other
  def self.try_convert(x) = "other"
end
class Inst
  def try_convert(x) = "instance"
end

def conv(k) = k.try_convert("x")
p conv(Text), conv(Mine), conv(Sub), conv(Other), conv(String)
p Text.try_convert("t"), Mine.try_convert("t"), Sub.try_convert("t")

def either(o) = o.try_convert("y")
p either(Inst.new), either(Text), either(Other)

# a class-side reader of the name answers in the builtin's place too
class Read < String
  class << self
    attr_reader :try_convert
  end
end
class ReadBelow < Read; end
class OwnThenRead < String
  def self.try_convert(x) = :custom
end
class OwnThenRead2 < OwnThenRead
  singleton_class.attr_reader :try_convert
end
[-> { Read.try_convert("x") }, -> { ReadBelow.try_convert("x") }, -> { OwnThenRead2.try_convert("x") }].each do |call|
  p call.call
rescue ArgumentError => e
  puts e.message
end
p Read.try_convert, OwnThenRead.try_convert("x")
