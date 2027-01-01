# each_with_index(n) and each_entry(n) with no block make an Enumerator that runs #each only when it is read.
class Tens
  include Enumerable
  def each(n = 4)
    puts "each #{n}"
    n.times { |i| yield i * 10 }
    self
  end
end

class Ones
  include Enumerable
  def each(n = 1)
    puts "ones #{n}"
    n.times { |i| yield i }
    self
  end
end

class Endless
  include Enumerable
  def each(n = 0)
    loop { yield n += 1 }
  end
end

class Pairs
  include Enumerable
  def each(n = 1) = n.times { |i| yield i, i + 1 }
end

class None
  include Enumerable
  def each = yield 1
end

class Items < Array
  def each(n = 1)
    puts "items #{n}"
    n.times { |i| yield i }
    self
  end
end

# a receiver of one class
e = Tens.new.each_with_index(2)
puts "made"
p e.to_a, e.next, e.first
p e.map { |v, i| v + i }
e = Tens.new.each_entry(3)
puts "made"
p e.to_a
e.each { |v| p v }
p Endless.new.each_entry(5).first(2), Endless.new.each_with_index(5).first(2)
p Pairs.new.each_entry(2).to_a, Pairs.new.each_with_index(2).to_a

# one of several
[Tens.new, Ones.new, Items.new].each do |t|
  n = 1
  e = t.each_with_index(n += 1)
  n = 5
  puts "made"
  p e.to_a
  e = t.each_entry(2)
  puts "made"
  p e.next
end
[Endless.new, Pairs.new].each { |t| p t.each_entry(2).first(2) }

# an #each that takes no argument refuses it when it runs
e = None.new.each_with_index(1)
puts "made"
begin
  e.to_a
rescue ArgumentError => x
  p x.message
end

def maybe(t) = t&.each_entry(1)&.to_a
p maybe(Tens.new), maybe(nil)

# the Enumerator has the object's size, and none where it has none
class Sized
  include Enumerable
  def each(n = 1) = n.times { |i| yield i }
  def size = 7
end
p Sized.new.each_entry(2).size, Sized.new.each_with_index(2).size, Tens.new.each_entry(2).size
[Sized.new, Tens.new].each { |t| p t.each_entry(2).size, t.each_with_index(2).size }

# a size an attr_reader gives is the Enumerator's too
class ReaderSized
  include Enumerable
  attr_reader :size
  def initialize = @size = 2
  def each(n = 3)
    n.times { |i| yield i }
    self
  end
end
p ReaderSized.new.each_entry(2).size
p ReaderSized.new.each_with_index(2).size
p ReaderSized.new.each_slice(2).size
p ReaderSized.new.each_entry(2).to_a
