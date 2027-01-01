# String#<, <=, >, >=, between? and clamp are built on String#<=>, which asks
# an object that is no String for its own <=> and turns the answer round
class Later
  def <=>(other) = other.is_a?(String) ? 7 : 0
end
class Unordered
  def <=>(other) = nil
end
class Plain
end
class Text
  def initialize(s) = @s = s
  def to_str = @s
  def <=>(other) = raise("not asked")
end

def show
  p yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

show { "abc" <=> Later.new }
show { "abc" < Later.new }
show { "abc" <= Later.new }
show { "abc" > Later.new }
show { "abc" >= Later.new }
show { "abc" < Unordered.new }
show { "abc" > Plain.new }
show { "abc" < Text.new("abd") }
show { "abc" >= Text.new("abd") }

[Later.new, Unordered.new, Plain.new, Text.new("abb"), 3, nil, :abd].each do |o|
  puts o.class
  show { "abc" <=> o }
  show { "abc" < o }
  show { "abc" <= o }
  show { "abc" > o }
  show { "abc" >= o }
  show { "abc".between?(o, o) }
  show { :abc < o }
end
show { "abc".clamp(Later.new, nil).class }
show { "abc".clamp(nil, Later.new) }
# one that asks the String back is answered nil
class Money
  attr_reader :cents
  def initialize(cents) = @cents = cents
  def <=>(other)
    return cents <=> other.cents if other.is_a?(Money)
    order = other <=> self
    order && -order
  end
end
text = +"5"
[Money.new(5), Money.new(6)].each do |m|
  show { "5" <=> m }
  show { "5" < m }
  show { text >= m }
  show { "5".between?(m, m) }
end
show { "5" < Money.new(5) }
# to_str is asked once
class Asked
  attr_reader :count
  def initialize = @count = 0
  def to_str = (@count += 1; nil)
end
asked = Asked.new
show { "abc" < asked }
p asked.count
class NoText
  def to_str = 5
  def <=>(other) = 1
end
begin
  "abc" < NoText.new
rescue TypeError => e
  puts e.message
end
# an answer orders by its sign, and one that is no number is asked `> 0`
class Ratio
  def <=>(other) = 0.5
end
class Word
  def <=>(other) = "x"
end
class Lost
  def <=>(other) = Float::NAN
end
show { "abc" < Ratio.new }
show { "abc" > Ratio.new }
show { "abc" < Word.new }
show { "abc" <=> Word.new }
show { "abc" <=> Lost.new }
show { "abc" <= Lost.new }
# the other side sees the receiver itself
class Seen
  attr_reader :other
  def <=>(other) = (@other = other; 1)
end
seen, text = Seen.new, +"abc"
show { text > seen }
show { seen.other.equal?(text) }
# growing the String inside <=> must not bypass the recursion guard
class Growing
  def initialize
    @calls = 0
  end
  def <=>(s)
    @calls += 1
    if @calls == 1
      s << ("x" * 10_000)
      s < self
    end
    0
  end
end
show { (+"abc") < Growing.new }
class GrowingCmp
  def initialize
    @calls = 0
  end
  def <=>(s)
    @calls += 1
    if @calls == 1
      s << ("x" * 10_000)
      return s <=> self
    end
    0
  end
end
show { (+"abc") <=> GrowingCmp.new }
