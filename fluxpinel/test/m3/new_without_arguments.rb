# X.new with no argument, for a builtin class that needs one, and nil where
# an argument is optional.
[Regexp, File, IO, Dir, Enumerator, Range, Integer, Symbol].each do |k|
  p k.new
rescue => e
  puts "#{k} #{e.class}: #{e.message}"
end
p((Regexp.compile rescue $!), (File.open rescue $!), (Dir.open rescue $!))
p File.expand_path("/a/../b", nil), File.expand_path("x", nil) == File.expand_path("x")
p Time.utc(2000, 1, 2, 3, 4, 5, nil), Time.local(2000, 1, 2, 3, 4, 5, nil).usec
p GC.disable, GC.disable, GC.enable, GC.enable
p Kernel.instance_method(:warn).parameters, method(:warn).parameters
