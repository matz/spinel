# An IO read out of a mixed Array is told CRuby's ArgumentError for a count
# its method refuses, as a typed IO is.
def try
  yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
rescue NoMethodError => e
  puts "NoMethodError: #{e.name}"
end

w = [IO.pipe[1], :x][ARGV.size]
out = [$stdout, :x][ARGV.size]
try { w.send(:sync=); puts "no error" }
try { out.send(:sync=); puts "no error" }
try { p w.send(:sync=, true, 1) }
try { w.sync = true; p w.sync }
try { p w.send(:sync, 1) }
try { p w.send(:fileno, 2) }
try { p out.send(:tty?, 1) }
try { p w.seek }
r = [IO.pipe[0], :x][ARGV.size]
try { p r.pread }
try { p [r.pread, 1] }
s = [:x, w][ARGV.size]
try { s.send(:sync=) }
