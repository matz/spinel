# A spawn, system or backtick writes out what $stdout holds first, and leaves
# a File's buffer alone, as CRuby does
path = "spawn_flush_#{$$}.txt"
f = File.open(path, "w")
begin
  f.write "held"
  $stdout.write "a "
  system("echo b")
  system("cat #{path}; echo .")
  $stdout.write "c "
  Process.wait Process.spawn("cat #{path}; echo d")
  p `cat #{path}`
  f.flush
  p `cat #{path}`
ensure
  f.close
  File.delete(path)
end
