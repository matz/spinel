#!ruby -i.orig
# -i edits ARGF's files in place: what the loop prints goes into each file
# (a child does the edit, so this process's output stays its own)
require "tmpdir"
a = File.join(Dir.tmpdir, "spinel_shebang_inplace_a_#{Process.pid}.txt")
b = File.join(Dir.tmpdir, "spinel_shebang_inplace_b_#{Process.pid}.txt")
File.write(a, "ab\ncd\n")
File.write(b, "ef\n")
p $-i
pid = fork do
  ARGV.replace([a, b])
  while (line = gets)
    print line.upcase
    puts "-"
  end
  puts "end"
end
Process.wait(pid)
p File.read(a), File.read(a + ".orig"), File.read(b), File.read(b + ".orig")
File.delete(a, a + ".orig", b, b + ".orig")
