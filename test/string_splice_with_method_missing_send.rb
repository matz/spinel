# A boxed String receives a three-argument store in a program whose
# method_missing forwards with public_send and another class defines
# []=; the store raised NoMethodError for String.
class Wrapper
  def initialize(value)
    @value = value
  end

  def method_missing(name, *args)
    @value.public_send(name, *args)
  end
end

class Bag
  def []=(key, value)
    value
  end
end

def to_string_value(obj)
  str = String.try_convert(obj)
  return str if str
  raise TypeError, "no"
end

def blank!(str, b, size)
  str[b, size] = " " * size
end

def put_range!(str, r, text)
  str[r] = text
end

def parse(string)
  string = to_string_value(string) unless String === string
  str = string.dup
  blank!(str, 1, 2)
  str
end

Bag.new[:a] = 1
p Wrapper.new(5).succ
p parse(+"abcdef")
p parse("hello")
s = put_range!(+"abcdef", 1..2, "XY")
p s
t = +"abcdef"
put_range!(t, 1..2, "XY")
p t
