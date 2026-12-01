# to_enum / enum_for naming map or a selecting method, on a builtin
# receiver and over a program method that forwards its block or yields
class W
  def initialize
    @a = [1, 2]
  end

  def map(&b) = @a.map(&b)
  def select(&b) = @a.select(&b)
end

class Y
  def pairs
    yield 1, :a
    yield 2, :b
    :done
  end
end

p W.new.enum_for(:map).each { |x| x * 2 }
p W.new.to_enum(:select).each { |x| x > 1 }
p [1].to_enum(:map).to_a
p [1, 2].enum_for(:map).each { |x| x * 10 }
p [1, 2].to_enum(:select).each { |x| x > 1 }
p [1, 2, 3].to_enum(:reject).each(&:odd?)
p [1, 2].to_enum(:collect).with_index { |x, i| x + i }
p({ a: 1, b: 2 }.to_enum(:map).to_a)
p({ a: 1, b: 2 }.to_enum(:select).each { |k, v| v > 1 })
p (1..3).to_enum(:map).each { |x| x * x }
p (1..4).enum_for(:find_all).each(&:even?)
boxed = [[1, 2, 3], 0][0]
p boxed.to_enum(:collect).each { |x| x + 1 }
p boxed.enum_for(:filter).to_a
p [].to_enum(:map).to_a
p [].enum_for(:select).each { |x| x }

# a yielding program method: each runs it with the block and returns its value
y = Y.new
p y.to_enum(:pairs).each { |a, b| }
r = []
y.enum_for(:pairs).each { |a, b| r << [b, a] }
p r
p y.to_enum(:pairs).to_a
