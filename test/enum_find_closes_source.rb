# find, detect, take_while, include? and any? with a pattern close the Enumerator they
# walk however they are left: its block's ensure runs before the call answers
$closed = 0
def early_plain = [1, 2].each_entry.find { |x| return x + 10 }
def src
  Enumerator.new do |y|
    y << 1
    y << 2
    y << 3
  ensure
    $closed += 1
  end
end
def show(value)
  puts "#{value.inspect} #{$closed}"
  $closed = 0
end
show src.find { |x| x == 2 }
show src.detect { |x| x == 9 }
show src.find(&:even?)
show src.find(-> { 7 }) { |x| x == 2 }
show src.find(-> { 7 }) { |x| x == 9 }
show src.take_while { |x| x < 2 }
show src.include?(2)
show src.member?(9)
show src.any?(2)
show src.all?(1)
show src.none?(2)
show src.one?(Integer)
show src.find.with_index { |x, i| x == 2 }
show(src.find { |x| next false if x == 1; true })
# a break, a raise, a throw and a return
show(src.find { |x| break 8 })
begin
  src.find { |x| raise "in block" }
rescue => e
  show e.message
end
show(catch(:k) { src.find { |x| throw :k, 5 } })
def early = src.find { |x| return x + 10 if x == 2 }
def early_prefix = src.take_while { |x| return x + 10 if x == 2; true }
def nested = [1, 2].each { |a| src.find { |x| return [a, x] if x == 2 } }
show early
show early_prefix
show nested
show 3.times.map { |i| src.find { |x| x > i } }
show(src.find { |x| src.find { |z| z == x } == 2 })
# what the ensure raises is raised by the call
bad = Enumerator.new do |y|
  y << 1
ensure
  raise "from ensure"
end
begin
  bad.find { |x| x == 1 }
rescue => e
  show e.message
end
def early_raise = bad_source.find { |x| return x }
def bad_source
  Enumerator.new do |y|
    y << 1
  ensure
    raise "from ensure"
  end
end
begin
  early_raise
rescue => e
  show e.message
end
# an ensure in the block runs before the source's
$order = []
def ordered
  Enumerator.new do |y|
    y << 1
    y << 2
  ensure
    $order << :source
  end
end
def returns = ordered.find { |x| begin; return x; ensure; $order << x; end }
def nexts = ordered.find { |x| begin; next(x == 2); ensure; $order << x; end }
def breaks = ordered.find { |x| begin; break x if x == 2; ensure; $order << x; end; false }
p returns, nexts, breaks, $order
# a return leaves nothing behind
n = 0
30_000.times { n += early_plain }
show n
# the Enumerator's own #next keeps its place
kept = src
kept.next
show [kept.find { |x| x == 2 }, kept.next]
show (1..).each.find { |x| x > 5 }
