class Name
  attr_reader :to_str

  def initialize(text)
    @to_str = text
  end
end

Pair = Struct.new(:to_str)
Item = Data.define(:to_str)
text = +"ok"
name = Name.new(text)
p String.try_convert(name).equal?(text)
p String.try_convert(Pair.new("pair"))
p String.try_convert(Item.new("item"))
p String.try_convert(Name.new(nil))
begin
  p String.try_convert(Name.new(42))
rescue TypeError => e
  p e.class
end

prefix = +"x"
p (prefix += [name, 0].first)
$txt = +"x"
p ($txt += [Item.new("ok"), 0].first)

class Label
  attr_reader :to_str

  def initialize
    @to_str = "label"
  end

  def ==(other)
    true
  end
end

def check_label(label)
  p "x" == [label, 0].first
  p String.try_convert(label)
end

class ChildLabel < Label
end

label = ChildLabel.new
check_label(label)
class ChildLabel
  private :to_str
end
check_label(label)
class ChildLabel
  public :to_str
end
check_label(label)
