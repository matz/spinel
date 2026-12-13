# The same splat runs at each block site. Convert once, even when
# the first answer was nil or the first receiver had no to_a.
class Keep
  def to_a
    puts "keep"
    nil
  end
end
class Bad
  def to_a = 1
end
class Pair
  def to_a = [3, 4]
end
class Plain; end

def spread = [*yield]
p spread { Keep.new }.first.class
begin
  p spread { Bad.new }
rescue TypeError => e
  p e.message
end
p spread { Pair.new }

def other = [*yield]
p other { Plain.new }.first.class
p other { Pair.new }
p other { Keep.new }.first.class
