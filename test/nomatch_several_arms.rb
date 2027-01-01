# A case/in of several arms that none takes gives the error the subject itself
# as its message: a String as it is, another value's to_s, and for nil the
# class's name. With one arm the message is the subject's inspect and why.
class Tag
  def initialize(n) = @n = n
  def to_s = "tag #{@n}"
  def inspect = "#<Tag>"
end
def pick(v)
  case v
  in 1 | 2 then :small
  in "a" then :a
  in [] then :none
  end
rescue NoMatchingPatternError => e
  [e.class, e.message, e.inspect]
end
def name(s)
  case s
  in "x" then 1
  in "y" then 2
  end
rescue NoMatchingPatternError => e
  e.message
end
def sym(s) = (case s; in :a then 1; in :b then 2; end)
def one(v) = (case v; in "a" then 1; end)
[1, "zz", :sym, 3, 2.5, nil, true, [1, "b", nil], { a: "b" }, 1..3, Tag.new(4), Tag].each { |v| p pick(v) }
s = +"text"
p name(s), name(s).equal?(s), name("").empty?
begin
  sym(:c)
rescue NoMatchingPatternError => e
  puts e.message, e.full_message(highlight: false)[/: (c .*)/, 1]
end
begin
  one("zz")
rescue => e
  puts e.message
end

# an object's to_str comes ahead of its to_s, as in raise
class Told
  def to_str = "told"
  def to_s = "shown"
end
begin
  case Told.new
  in "x" then 1
  in [1] then 2
  end
rescue NoMatchingPatternError => e
  p e.message
end
