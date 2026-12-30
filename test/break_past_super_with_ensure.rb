# A break out of an #each that calls super, the parent's body with an ensure or a rescue: the locals the block wrote
# before the break keep their values. The optimized program read the ones from before the loop.
class Closing
  def each
    [1, nil, 3].each { |x| yield x }
    self
  ensure
    $closed = true
  end
end
class Plain < Closing
  def each = super
end
class Doubled < Closing
  def each = super { |x| yield x && x * 2 }
end
class Third < Plain
  def each
    super
    self
  end
end

class Careful
  def each
    begin
      [4, nil, 6].each { |x| yield x }
    rescue ArgumentError
      yield :rescued
    end
    self
  end
end
class Kept < Careful
  def each = super
end

def full?(o)
  answer = true
  o.each { |x| unless x then answer = false; break end }
  answer
end

def before_nil(o)
  n = 0
  last = nil
  o.each do |x|
    break if x.nil?
    n += 1
    last = x
  end
  [n, last]
end

p full?(Plain.new), full?(Doubled.new), full?(Third.new), full?(Kept.new)
p before_nil(Plain.new), before_nil(Doubled.new), before_nil(Third.new), before_nil(Kept.new)

def in_kept
  found = :none
  Kept.new.each { |x| found = x; break if x == 6 }
  found
end
p in_kept

flag = true
sum = 0
Plain.new.each { |x| flag = false; sum += x || 10; break if sum > 10 }
p flag, sum, $closed
