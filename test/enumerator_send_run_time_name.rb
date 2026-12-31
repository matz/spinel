# A send of a name the run time gives to an Enumerator, typed as one from the start or not.
rg = (1..4).find(proc { 0 })
p rg.send([:each, :itself][ARGV.size]) { |x| x.even? }
m = [:next, :size, :peek, :rewind][ARGV.size]
e = [3, 1, 2].each
p e.send(m)
p e.public_send([:next, :size][ARGV.size])
w = %w[a b].each_with_index
%w[to_a count first].each { |n| p w.send(n) }
name = "ma" + "p"
p e.send(name) { |x| x * 2 }
p [3, 1].each_slice(1).send([:map, :select][ARGV.size]) { |x| x.size }
begin
  e.send("no_" + "such")
rescue NoMethodError => err
  puts err.message
end
p e.send([:with_index, :each][ARGV.size], 1).to_a
