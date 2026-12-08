# A Range#=== defined by the program must not stop a `case` over a boxed
# value (String#unicode_normalize runs one on its encoding) from building.
module CompareWithRange
  def ===(value)
    if value.is_a?(::Range)
      value.begin == self.begin
    else
      super
    end
  end
end

Range.prepend(CompareWithRange)

# (a class made from a variable: the build fails only with such a `new` in the program)
class Box
end

def build(klass)
  klass.new
end

build(Box)

p "é".unicode_normalize(:nfc) == "é"
p "é".unicode_normalize(:nfd).length
p((1..3) === 2)
p((1..3) === (1..5))
p((1..3) === (2..5))

def kind(x)
  case x
  when 1..3 then :low
  when 4..6 then :mid
  else :other
  end
end
p kind(2), kind(5), kind(9)
