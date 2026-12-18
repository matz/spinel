class Bag
  include Enumerable
end
class Unused < Bag
  def each
    yield 1
  end
end

a = 0
begin
  Bag.new.zip([a=1], [a=2], [a=3], [a=4], [a=5], [a=6], [a=7], [a=8], [a=9])
rescue NoMethodError => e
  p e.name, e.receiver.class, a
end
