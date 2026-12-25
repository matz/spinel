# The name is known only at run time.
module M; V = 1; end
n = ARGV.empty? ? :V : :W
M.send(:remove_const, n)
