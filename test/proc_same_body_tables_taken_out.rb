# spinel: not-cruby -- reads the C bin/spinel writes; the .expected is authored
# A block's proc that reads as one written before is made from that one, and
# the parameter tables and capture struct written ahead for it are taken out
# of the C. Blanked with spaces in place, they ran into the next declaration
# as one line, tens of thousands of spaces long in a big program: past what a
# backtracking regexp scan of the C can take (Fluxpinel's entry_gen).
require "tmpdir"

dir = File.join(Dir.tmpdir, "spinel_proc_same_#{Process.pid}")
Dir.mkdir(dir)
begin
  src = File.join(dir, "set_new.rb")
  File.write(src, "require 'set'\np Set.new([1, 2]) { |x| x * 2 }.size\np Set.new([3]).size\n")
  c_path = File.join(dir, "set_new.c")
  ok = system("bin/spinel", "-S", src, out: c_path, err: File::NULL)
  puts "compiled=#{ok}"
  c = File.read(c_path)
  puts "declarations=#{c.lines.count { |l| l.start_with?("static ", "typedef ") } > 0}"
  puts "indented_declarations=#{c.lines.count { |l| l.match?(/\A +(static|typedef) /) }}"
  puts "longest_space_run=#{c.scan(/ +/).map(&:size).max <= 200}"
  bin = File.join(dir, "set_new")
  ok = system("bin/spinel", "-o", bin, src, out: File::NULL, err: File::NULL)
  puts "built=#{ok}"
  puts IO.popen([bin], &:read)
ensure
  Dir.glob(File.join(dir, "*")).each { |f| File.delete(f) }
  Dir.rmdir(dir)
end
