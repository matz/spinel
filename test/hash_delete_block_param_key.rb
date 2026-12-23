# Hash#delete(key) { |k| } hands the block the key it did not find, typed
# as the key, whatever the block does with it where it does not run
h = { "a" => 1, "b" => 2 }
p h.delete("a") { |k| begin; rescue StandardError; k << { a: 1 }; end; "no #{k}" }
p h.delete("z") { |k| k << "!" if ARGV.size > 99; "no #{k}" }
p h.delete("z") { |k| k + "?" }
s = { a: 1 }
p s.delete(:q) { |k| k.to_s * 2 }
n = { 1 => :x }
p n.delete(7) { |k| k * 3 }
p h, s, n
