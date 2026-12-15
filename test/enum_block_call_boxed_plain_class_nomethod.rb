# A boxed Enumerable call whose receiver may also be an instance of a class
# with neither Enumerable nor #each raises NoMethodError for the method the
# call names, beside a class method of the name, a class with its own
# method and a class with Enumerable behind it.
class Registry
  def self.partition = [[:registry], []]
end
class Split
  def partition = [[:split], []]
end
class SubSplit < Split; end
class Bag
  include Enumerable
  def each
    yield 1; yield 2; yield 3
  end
end
class OwnBag
  include Enumerable
  def each = yield(1)
  def partition = :ownbag
end
class Plain; end
class Sub
  attr_reader :silenceable
  def initialize(s) = @silenceable = s
end
def pick(n)
  case n
  when 0 then [Sub.new(true), Sub.new(false)]
  when 1 then Registry
  when 2 then Split.new
  when 3 then SubSplit.new
  when 4 then Bag.new
  when 5 then OwnBag.new
  when 6 then {a: 1, b: 2}
  when 7 then (1..4)
  else Plain.new
  end
end
(0..8).each do |i|
  begin
    p [i, pick(i).partition { |x| x.respond_to?(:silenceable) ? x.silenceable : (x.is_a?(Array) ? true : x.to_s.size > 0 && x.hash.even?) }.class]
  rescue NoMethodError => e
    p [i, e.message]
  end
end
p pick(4).partition(&:odd?)
p pick(6).partition { |k, v| v.odd? }
p pick(7).partition(&:even?)
