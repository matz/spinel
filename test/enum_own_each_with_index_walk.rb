# An each_with_index the program gives Enumerable runs as written: what its
# block ends with is what each gets back, and a push in it stays a push.
module Enumerable
  def each_with_index
    j = 0
    if block_given?
      each do |x|
        yield x, j
        j += 1
      end
      self
    else
      pairs = []
      each do |x|
        pairs << [x, j]
        j += 1
        nil
      end
      pairs
    end
  end
end

class Source
  include Enumerable
  def each
    a = yield(3)
    b = yield(1)
    puts "fed #{a.inspect} #{b.inspect}"
    self
  end
end

p Source.new.each_with_index
Source.new.each_with_index { |x, i| 7 }
