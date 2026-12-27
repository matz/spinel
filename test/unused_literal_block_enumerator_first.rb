# An Enumerator's first given a block it never runs stops at the first element.
class Pairs
  include Enumerable
  def each
    yield 2, :b
    puts "went on"
    yield 3, :c
  end
end
p Pairs.new.each_slice(1).first { }
