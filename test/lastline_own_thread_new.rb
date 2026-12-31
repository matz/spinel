# The program's own Thread.new shares its caller's $_; Thread.start is the
# builtin's, whose block has a $_ of its own.
class Thread
  def self.new = yield
end

def own_new
  $_ = "outer"
  Thread.new { $_ = "inner" }
  $_
end
p own_new

def builtin_start
  $_ = "outer"
  Thread.start { $_ = "inner" }.join
  $_
end
p builtin_start
