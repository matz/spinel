# Range#bsearch with a block that answers a String or nil: a nil answer
# searches up as it does for any block, and only a String raises the
# TypeError.
p((0..3).bsearch { |x| "a" if ARGV.any? })
v = ARGV.any? ? "a" : nil
p((0..3).bsearch { |x| v })
p((..0).bsearch { |x| "a" if ARGV.any? })
p((0..3).bsearch { |x| :s if ARGV.any? })
begin
  p((0..3).bsearch { |x| "a" })
rescue TypeError => e
  p e.message
end
begin
  p((0..3).bsearch { |x| "a" if ARGV.empty? })
rescue TypeError => e
  p e.message
end
p((0..9).bsearch { |x| x >= 4 })
p((0..9).bsearch { |x| 4 <=> x })
