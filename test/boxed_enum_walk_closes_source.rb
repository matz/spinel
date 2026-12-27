# a walk of an Enumerator whose class is known at run time alone closes it however the
# walk is left: its block's ensure runs before the call answers
$order = []
def src
  e = Enumerator.new do |y|
    y << 1
    y << 2
    y << 3
  ensure
    $order << :closed
  end
  [e, 1, nil].first
end
def show(value)
  puts "#{value.inspect} #{$order}"
  $order = []
end
show src.find { |x| x == 2 }
show src.take_while { |x| x < 2 }
show src.include?(2)
show src.any? { |x| x == 2 }
show src.any?
show src.all?(String)
show src.none?(1..2)
show src.one?(Integer)
show src.any?(2)
show src.find_index(2)
show src.first(2)
show(src.each { |x| break x })
show(src.map { |x| break x })
show(src.select { |x| break x })
show(src.reject { |x| break x })
show(src.each_with_index { |x, i| break [x, i] })
show(src.inject { |a, x| break x })
show(src.each_slice(2) { |x| break x })
show src.map { |x| x + 1 }
# a return, a raise and a throw
def early(m) = src.each { |x| return x + m if x == 2 }
def early_map = src.map { |x| return x }
show early(10)
show early_map
[-> { src.each { raise "in block" } }, -> { src.map { raise "in block" } }, -> { src.select { raise "in block" } }].each do |f|
  f.call
rescue => e
  show e.message
end
show(catch(:k) { src.each { |x| throw :k, 5 } })
# an ensure in the block runs first
def returns = src.each { |x| begin; return x; ensure; $order << x; end }
def nexts = src.map { |x| begin; next x * 2; ensure; $order << x; end }
def breaks = src.select { |x| begin; break x if x == 2; ensure; $order << x; end; false }
show returns
show nexts
show breaks
show [5, 6].map { |i| src.find { |x| x == i - 4 } }
# the Enumerator's own #next keeps its place
kept = src
kept.next
show [kept.find { |x| x == 2 }, kept.next]
n = 0
20_000.times { n += early(0) }
$order.clear
show n

# find on a local of more than one kind
def two
  Enumerator.new do |y|
    y << 1
    y << 2
  ensure
    puts "closed"
  end
end
kinds = two
kinds = 2.5 if ARGV.size > 99
begin
  kinds.find { |x| x > 5 || raise("in find") }
rescue => e
  p e
end
p kinds.find { |x| x == 1 }
broken = kinds.find { |x| break :broke if x == 2; false }
p broken
def early_find(r)
  r = 3 if ARGV.size > 99
  r.detect { |x| return x + 10 if x == 1; false }
end
p early_find(two)
p catch(:t) { kinds.find { |x| x > 5 || throw(:t, :thrown) } }
def by_default(r, k = r.detect { |v| v > 5 || raise("opt") }) = k
begin
  by_default(kinds)
rescue => e
  p e
end
