# find, max_by, min_by and tally called without their optional argument
# answer the element's own type: the copy's `ifnone.call` and no-false
# arms are decided away. The forms that pass the argument keep them.

#: (Array[Integer] a, Integer t) -> Integer
def first_above(a, t)
  r = a.find { |x| x > t }
  r.nil? ? -1 : r
end

puts first_above([3, 9, 4, 12], 5)
puts first_above([3, 9, 4, 12], 50)
puts (0...5).max_by { |i| (i - 2).abs } || -1
puts [0.5, 2.5, -1.0].min_by { |x| -x }
puts [1, 2, 2].tally.inspect
p [].find { |x| x }

# the argument given: ifnone runs, n counts, hash collects
puts [1, 2].find(-> { -1 }) { |x| x > 5 }
puts [1, 7].find(-> { -1 }) { |x| x > 5 }
p [4, 1, 3].max_by(2) { |x| x }
p [4, 1, 3].min_by(2) { |x| x }
h = { 9 => 1 }
p [9, 8].tally(h)
p [1, 2].detect(proc { :none }) { |x| x > 2 }

# false is no nil: CRuby calls it, or refuses it as a count
begin
  [1].find(false) { |x| x > 5 }
rescue NoMethodError => e
  puts e.class
end
begin
  [1].max_by(false) { |x| x }
rescue TypeError => e
  puts e.message
end
begin
  [1].min_by(false) { |x| x }
rescue TypeError => e
  puts e.message
end
begin
  [1].tally(false)
rescue TypeError => e
  puts e.message
end

# through send, whose argument the copy cannot see
p [1, 2].send(:find, -> { 0 }) { |x| x > 5 }
p [1, 2].send(:max_by) { |x| -x }
