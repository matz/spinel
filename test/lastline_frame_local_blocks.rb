# $_ belongs to the method that names it, lexically: its blocks share it, a
# caller's block run by yield sees the caller's, and a parameter default
# writes the method's own
require "stringio"
RO = /o/

def tilde_only = ~RO
p tilde_only

def invoke
  $_
  yield
end
$_ = "outer"
invoke { p $_ }

def blk_write
  $_ = "mine"
  yield
  $_
end
p(blk_write { $_ = "caller's" })
p $_

def with_default(x = ($_ = "default"))
  $_
end
p with_default, $_
p with_default(1), $_

def default_raises(x = ($_ = "g"), y = raise("boom"))
  $_
end
begin
  default_raises
rescue => e
  p e.message, $_
end

def kw_default(k: ($_ = "kw")) = [k, $_]
p kw_default, kw_default(k: 1), $_

def lines
  $stdin.gets
  r = []
  [1, 2].each { |i| r << [i, $_] }
  r
end
p lines
p $_

def nested
  $_ = "nested"
  -> { [~RO, $_] }.call
end
p nested

class Feed
  def gets = "feed"
end

def only_writes
  $_ = "x"
  r = [StringIO.new(+"s\n"), Feed.new].first
  r.gets
end
p only_writes
