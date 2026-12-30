# An early exit from a block of a lazy chain closes the Enumerator the chain
# reads: the ensure of its generator runs before the caller goes on.
def src(name)
  Enumerator.new do |y|
    begin
      y << 1; y << 2; y << 3; y << 4
    ensure
      puts "closed #{name}"
    end
  end
end

# return, from a chain in a local and from one written in place
def in_local
  rows = src(:local).lazy.map { |x| x * 2 }
  rows.each { |x| return x }
  nil
end
p in_local
def in_place
  src(:place).lazy.map { |x| x * 2 }.each { |x| return x }
  nil
end
p in_place

# break and raise
def broken
  rows = src(:break).lazy.map { |x| x * 2 }
  rows.each { |x| break if x > 2 }
  puts "after break"
end
broken
def raised
  rows = src(:raise).lazy.map { |x| x * 2 }
  rows.each { |x| raise "boom" }
rescue => e
  puts e.message
end
raised

# a block of a stage raises, under each and under a terminal with an answer
def stage_raise
  n = 0
  src(:s).lazy.map { |x| n += 1; raise "at #{x}" if x == 2; x }.first(3)
rescue => e
  puts "#{e.message} n=#{n}"
end
stage_raise
def to_a_raise = src(:t).lazy.select { |x| x < 9 || true }.map { |x| Integer("z") }.to_a
begin
  to_a_raise
rescue ArgumentError => e
  puts e.class
end
def both
  src(:a).lazy.zip(src(:b)).each { |a, b| break if a == 2 }
  puts "both done"
end
both
# throw, next, and locals kept
def thrown
  seen = []
  r = catch(:out) do
    rows = src(:c).lazy.map { |x| x * 10 }
    rows.each { |x| seen << x; next if x == 10; throw :out, x }
    :end
  end
  p r, seen
end
thrown
# an ensure of the method's own, and a nested one
def nested
  total = 0
  src(:o).lazy.map { |x| x }.each do |x|
    src(:i).lazy.map { |y| y + x }.each { |y| total += y; break if y > 3 }
    return total if x == 2
  end
ensure
  puts "own #{total}"
end
p nested
# to the end, as before
src(:e).lazy.map { |x| x + 1 }.each { |x| print x, " " }
puts
p src(:f).lazy.map { |x| x + 1 }.first(2)
2.times { |i| src(i).lazy.map { |x| x }.each { |x| break if x > i } }
