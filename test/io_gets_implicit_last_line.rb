require "tmpdir"
Dir.mktmpdir do |dir|
  path = File.join(dir, "in.txt")
  f = File.open(path, "w"); f.puts "hello"; f.close
  g = File.open(path)
  g.gets
  print
  puts "x" if ~ /ell/
  g.close
end
