# `obj.m.each { }` where the program's method m answers an Enumerator and
# takes no block: the Enumerator's each runs the block, and answers what
# Enumerator#each answers, as it does when the Enumerator is held first.
class W
  attr_reader :held
  def initialize = @held = [7, 8].each
  def en = [1, 2].each
  def gen = Enumerator.new { |y| y << 1; y << 2; :g }
  def plain
    yield 1
    yield 2
    :fin
  end
  def te = to_enum(:plain)
  def loud
    print "loud "
    [3, 4].each_with_index
  end
  # takes its block: the block form is the Enumerator's each
  def walk(&b)
    return enum_for(:walk) unless b
    [5, 6].each(&b)
    :walked
  end
end
class V
  def en = %w[a b].each
end

w = W.new
p w.en.each { |x| print x, " " }
p w.gen.each { |x| print x, " " }
p w.te.each { |x| print x, " " }
p w.held.each { |x| print x, " " }
p w.loud.each { |x, i| print x, i, " " }
p w.walk.each { |x| print x, " " }
x = w.gen.each { |v| print v * 10, " " }
p x
w.en.each { |v| print v, "! " }
puts
# map, select and each_with_index chained the same way
p w.en.map { |v| v * 2 }
p w.gen.select { |v| v > 1 }
p w.te.each_with_index { |v, i| print v, i, " " }
# a receiver known only at run time
[w, V.new].each do |o|
  p o.en.each { |v| print v, " " }
end
# a Struct or Data member holding an Enumerator
S = Struct.new(:e)
p S.new([1, 2].each).e.each { |v| print v, " " }
D = Data.define(:e)
p D.new(e: Enumerator.new { |y| y << 3; y << 4; :d }).e.each { |v| print v, " " }
class K < Struct.new(:e, :f)
end
p K.new([5].each, 0).e.each { |v| print v, " " }
