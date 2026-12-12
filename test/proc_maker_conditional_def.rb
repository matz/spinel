# A `proc` or `lambda` the program defines under a condition may not have
# been made where the call runs: Kernel's answers there, and a forwarded
# callable it makes is still a Proc.
require "tmpdir"
dir = File.join(Dir.tmpdir, "proc_maker_cond_#{Process.pid}")
Dir.mkdir(dir)
File.write(File.join(dir, "a.txt"), "x\n")
pat = File.join(dir, "*.txt")
maybe = ARGV.size > 5
if maybe
  def proc(*) = :prog
end
pr = proc { |x| x.to_s + "?" }
p pr.call(1), pr.lambda?
if maybe
  def lambda(*) = :prog
end
la = lambda { |x| x.to_s + "!" }
p la.call(1), la.lambda?
def lambda(*) = :prog if maybe
lm = lambda { |x| x.to_s + "!" }
p lm.call(2), lm.lambda?
seen = []
Dir.glob(pat, &lambda { |f| seen << File.basename(f) })
p seen
File.delete(File.join(dir, "a.txt"))
Dir.rmdir(dir)
