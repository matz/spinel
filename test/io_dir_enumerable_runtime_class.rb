m = Enumerable
d = Dir.new("/")
io = $stdin
r = 1..2
a = [3, d, io, r, [1], "s"]
a.each { |v| puts "#{v.class} #{v.is_a?(m)} #{m === v}" }
