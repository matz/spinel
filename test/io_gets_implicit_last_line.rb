f = File.open("/tmp/mz_in.txt", "w"); f.puts "hello"; f.close
g = File.open("/tmp/mz_in.txt")
g.gets
print
puts "x" if ~ /ell/
