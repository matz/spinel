# Range#bsearch with a block that may `next` a value of another kind
# than its tail's.
p (1..100).bsearch { |x| next "s" if ARGV.size > 99; x >= 40 }
p (1..100).bsearch { |x| next Comparable if ARGV.size > 99; x >= 41 }
p (1..100).bsearch { |x| next "s" if ARGV.size > 99; 42 <=> x }
p (1..100).bsearch { |x| next nil if x < 10; x >= 12 }
begin
  (1..10).bsearch { |x| next "s" if x == 5; x >= 3 }
rescue TypeError => e
  puts e.message
end
