# A spawn writes out what $stdout and $stderr hold first, also where the
# program assigned them a File, as CRuby does
path = "spawn_flush_re_#{$$}.txt"
f = File.open(path, "w")
begin
  old = $stdout
  $stdout = f
  print "held "
  r = `cat #{path}`
  $stdout = old
  p r
  $stderr = f
  $stderr.print "err "
  system("cat #{path}; echo .")
  $stderr = STDERR
  g = File.open(path + "2", "w")
  g.write "other"
  p `cat #{path}2`
  g.close
ensure
  f.close
  File.delete(path)
  File.delete(path + "2") if File.exist?(path + "2")
end
