# A call that is the last statement of a block whose answers Ruby throws
# away (an `each` or `times`) does
# not read the method's value: record_draw and note_row compile as void C
# functions (unread_return_block_proc.rb: a block run as a proc). A block
# whose answer Ruby reads still reads it: an Enumerator's walk hands it back to
# its generator as `y.yield`'s value, directly (fed) or through a program
# method that walks one (gen_fed), and a map collects it (mapped).
class Acc
  def initialize
    @parts = []
  end
  attr_reader :parts

  def add(x)
    @parts << x
  end
end

class Gen
  def initialize(acc)
    @g = Enumerator.new do |y|
      got = y.yield(5)
      acc.add(got.size)
    end
  end

  def walk
    @g.each { |x| yield x }
    self
  end
end

class Fit
  def initialize(acc)
    @acc = acc
  end

  def record_draw(i)
    @acc.add(i) if i > 0
  end

  def note_row(r)
    return if r.nil?
    @acc.add(r * 10)
  end

  def fed(x)
    @acc.add(x + 100) if x > 0
  end

  def gen_fed(x)
    @acc.add(x + 400) if x > 0
  end

  def mapped(x)
    @acc.add(x + 200) if x > 0
  end

  def run(sweeps, rows)
    sweeps.times do |s|
      record_draw(s) if s.odd?
    end
    rows.each { |r| note_row(r) }
    gen = Enumerator.new do |y|
      got = y.yield(1)
      @acc.add(got.size)
    end
    gen.each { |x| fed(x) }
    Gen.new(@acc).walk { |x| gen_fed(x) }
    p [1, 2].map { |x| mapped(x) }.size
    @acc.parts.size
  end
end

acc = Acc.new
p Fit.new(acc).run(4, [1, nil, 2])
p acc.parts
