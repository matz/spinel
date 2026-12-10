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

# a local of the program's own named like the method's $_ is no read of it
def own_local
  __ll_user = 1
  __ll_user
  r = [StringIO.new(+"s\n"), Feed.new].first
  r.gets
end
p own_local

def defined_lastline = defined?($_)
p defined_lastline

# compound writes are the method's too
$_ = "outer"
def compound
  $_ = "a"
  $_ += "b"
  $_ ||= "z"
  $_
end
p compound, $_
def and_write
  $_ &&= "c"
  $_
end
p and_write, $_

# every default of a method whose defaults name $_ runs in it, in order
def read_default(x = $_) = [x, $_]
p read_default, read_default(1)
def two_kw(x: ($_ = "x"), y: ($_ = "y")) = $_
p two_kw(y: "given"), two_kw, two_kw(x: 1)
def ordered(x = ($_ = (puts("first"); "v")), y = puts("second")) = $_
p ordered
