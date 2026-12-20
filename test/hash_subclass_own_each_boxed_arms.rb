# Hash subclasses with their own each, on a receiver known only at run time:
# however many classes the value may be, whatever one kind of value they
# yield, and with a break in an iterator's block.
class Q0 < Hash
  def each
    yield 0
    self
  end
end
class Q1 < Hash
  def each
    yield 1
    self
  end
end
class Q2 < Hash
  def each
    yield 2
    self
  end
end
class Q3 < Hash
  def each
    yield 3
    self
  end
end
class Q4 < Hash
  def each
    yield 4
    self
  end
end
class Q5 < Hash
  def each
    yield 5
    self
  end
end
class Q6 < Hash
  def each
    yield 6
    self
  end
end
class Q7 < Hash
  def each
    yield 7
    self
  end
end
class Q8 < Hash
  def each
    yield 8
    self
  end
end
class Q9 < Hash
  def each
    yield 9
    self
  end
end
class Q10 < Hash
  def each
    yield 10
    self
  end
end
class Q11 < Hash
  def each
    yield 11
    self
  end
end
class Q12 < Hash
  def each
    yield 12
    self
  end
end
class Q13 < Hash
  def each
    yield 13
    self
  end
end
class Q14 < Hash
  def each
    yield 14
    self
  end
end
class Q15 < Hash
  def each
    yield 15
    self
  end
end
class Q16 < Hash
  def each
    yield 16
    self
  end
end
class Q17 < Hash
  def each
    yield 17
    self
  end
end
all = [Q0.new, Q1.new, Q2.new, Q3.new, Q4.new, Q5.new, Q6.new, Q7.new, Q8.new, Q9.new, Q10.new, Q11.new, Q12.new, Q13.new, Q14.new, Q15.new, Q16.new, Q17.new]
all.each { |o| o[:z] = 0 }
p all.map { |o| o.first }
p all.map { |o| o.map { |e| e } }
p all.map { |o| o.count }
p all.map { |o| o.sort }
p all.map { |o| o.each_with_index.to_a }

class Args < Hash
  def each(n = 0)
    yield n
    yield n + 1
    self
  end
end
args = Args.new
args[:z] = 0
[args, [5, 6]].each do |o|
  p o.reverse_each { |e| break e * 10 }
  p o.each_entry { |e| break e * 10 }
  p o.each_slice(1) { |e| break e }
  p o.each_with_index { |e, i| break [e, i] }
  p o.reverse_each { |e| e }.equal?(o)
  next if o.is_a?(Array)
  p o.reverse_each(3) { |e| break e * 10 }
  p o.each_with_index(3) { |e, i| break [e, i] }
  p o.each_entry(3) { |e| break e * 10 }
  p o.each_entry(3).to_a
end
