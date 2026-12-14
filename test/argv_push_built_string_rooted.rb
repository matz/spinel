# spinel: gc-stress
# ARGV is there before a value pushed onto it is built: reading it beside
# the new String allocates nothing.
ARGV << ["dir", "argv-push.txt"].join("/")
ARGV.push(["dir", "argv-push-2.txt"].join("/"))
junk = (0...2_000).map { |i| format("dir/zz-%06d", i) }
p ARGV, junk.size
