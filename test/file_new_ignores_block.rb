# File.new takes no block: one given is left unused, and the answer is the open
# file, where File.open runs the block and closes the file.
def with_block(path, &blk) = File.new(path, &blk)
def of_class(k, path, &blk) = k.new(path, &blk)
def of_splat(k, *args, &blk) = k.new(*args, &blk)
def pick(n) = [File, Array][n]

f = File.new(__FILE__) { |x| puts "not run #{x}" }
p f.class, f.closed?
puts f.gets
f.close

unused = proc { puts "not run" }
[with_block(__FILE__) { puts "not run" }, with_block(__FILE__), File.new(__FILE__, "r", &unused),
 File.new(__FILE__, "r", &nil)].each do |g|
  p g.closed?
  g.close
end

g = of_class(pick(ARGV.size), __FILE__) { puts "not run" }
p g.class, g.closed?
g = of_splat(pick(ARGV.size), __FILE__, "r") { puts "not run" }
p g.class, g.closed?
p of_splat(pick(ARGV.size + 1), 2, 0)

# With no path the count is wrong, block or not.
def none(&blk) = File.new(&blk)
2.times do |i|
  i == 0 ? none { } : none
rescue ArgumentError => e
  puts e.message
end

p File.open(__FILE__) { |x| x.closed? }
