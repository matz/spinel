# An Enumerable method with a block on a boxed receiver that may be an
# Array, a Class whose class method has the name, or an instance of a class
# with its own method of the name: the Array takes the builtin's walk.
# Left whole beside the two other arms, the call raised NoMethodError for
# the Array's own partition.
class Registry
  def self.partition = [[:registry], []]
end

class Split
  def partition = [[:split], []]
end

class Sub
  attr_reader :silenceable
  def initialize(s) = @silenceable = s
end

class Plain; end

def pick(n)
  case n
  when 0 then [Sub.new(true), Sub.new(false), Sub.new(true)]
  when 1 then Registry
  when 2 then Split.new
  else Plain.new
  end
end

p pick(0).partition(&:silenceable).map(&:size)
p pick(0).group_by { |s| s.silenceable }.keys
p pick(1).partition
p pick(2).partition
begin
  pick(3).partition(&:silenceable)
rescue NoMethodError => e
  puts e.message
end
