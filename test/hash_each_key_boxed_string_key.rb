# each_key into a parameter boxed by a use in the block (`k << 1` where it
# does not run): the String key is handed over boxed, frozen as the key is
h = { "7" * 25 => 1, "ab" => 2 }
h.each_key { |k| ARGV.size > 99 && (k << 1..3); p k.length }
h.each_key { |k| k << "x" if ARGV.size > 99; p [k, k.frozen?] }
h.each_key do |k|
  k << "x" if k.size < 3
rescue FrozenError => e
  p e.class
end
p h
