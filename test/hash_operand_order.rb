# A fetch block decides the value on a miss. The default still runs.
h = {1 => 2}
p h.fetch((puts "key"; 1), (puts "default"; 3)) { 4 }
p h.fetch((puts "key"; 2), (puts "default"; 3)) { 4 }
p h.fetch(1, (h[1] = 9; 3)) { 4 }
p h&.fetch(1, (puts "safe"; [])) { 4 }

def early_exit(hash)
  hash.fetch(1, (return :early; 0)) { 4 }
end
p early_exit(h)

# Check emptiness after the seed runs.
begin
  p h.sum((puts "seed"; 3))
rescue TypeError
  puts "error"
end
p h.sum((h.clear; 7))

# Both forms of delete check the frozen receiver after evaluating the key.
f = {"k" => 1}
f.freeze
begin
  p f.delete((puts "plain"; "k"))
rescue FrozenError
  puts "frozen"
end
begin
  p f.delete((puts "block"; "k")) { 8 }
rescue FrozenError
  puts "frozen"
end
begin
  p f.delete((raise "key failed"; "k")) { 8 }
rescue RuntimeError => e
  p e.message
end

# A nilable Integer key misses without coercion. Freeze wins over a miss.
numbers = {1 => 2}
missing = [1][ARGV.size + 2]
p numbers.delete(missing) { |k| p k; 8 }
p numbers.delete([1][ARGV.size]) { raise "unexpected miss" }
p numbers
numbers.freeze
begin
  p numbers.delete(missing) { raise "unexpected yield" }
rescue FrozenError
  puts "frozen"
end
