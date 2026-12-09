# The same where $stdout may hold a value that is no File
require "stringio"
path = "spawn_flush_rb_#{$$}.txt"
f = File.open(path, "w")
begin
  $stdout = StringIO.new
  print "lost"
  $stdout = f
  print "held "
  r = `cat #{path}`
  $stdout = STDOUT
  p r
ensure
  f.close
  File.delete(path)
end
