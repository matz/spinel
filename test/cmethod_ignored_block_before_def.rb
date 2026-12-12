# A builtin class method that ignores a block, called with one before the
# program's later def of that name: the builtin runs blockless and the block
# never runs. The entry asked the instance table, and File.basename's or
# Time.at's block was handed to the builtin as an always-nil &blk.
$acc = []
def base(path) = File.basename(path) { $acc << :basename }
def stamp(t) = Time.at(t) { $acc << :at }.to_i
def present(path) = File.exist?(path) { $acc << :exist }
pr = proc { $acc << :proc }
def base_pr(path, pr) = File.basename(path, &pr)
p base("a/b.txt")
p stamp(7)
p present(__FILE__)
p base_pr("x/y.rb", pr)
p $acc
def File.basename(*) = :mine
def Time.at(*) = :later
p base("a/b.txt")
p base_pr("x/y.rb", pr)
p Time.at(1)
p $acc
