# A builtin class method that runs its block, called with one before the
# program's later def of that name: the builtin runs the block (a literal
# one or a forwarded callable) until the def runs, and the def's method
# after it.
require "tmpdir"
dir = File.join(Dir.tmpdir, "spinel_cmethod_runs_def_#{Process.pid}")
Dir.mkdir(dir)
path = File.join(dir, "f.txt")
File.write(path, "a\nb\n")
def first_line(path) = File.open(path) { |f| f.gets }
def first_line_pr(path)
  pr = proc { |f| f.gets.chomp }
  File.open(path, &pr)
end
def names(dir) = Dir.glob(File.join(dir, "*")).map { |e| File.basename(e) }
def each_name(dir, acc) = Dir.each_child(dir) { |e| acc << e }
p first_line(path)
p first_line_pr(path)
acc = []
each_name(dir, acc)
p acc, names(dir)
File.delete(path)
Dir.rmdir(dir)
def File.open(*) = :mine
def Dir.each_child(*) = :later
p first_line(path)
p first_line_pr(path)
p each_name(dir, acc)
