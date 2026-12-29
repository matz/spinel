# The same mixed receiver, in a method whose only read of $_ is a ~ on a
# Regexp: the ~ matches the line the gets set.
require "stringio"
class Feed
  def gets = "feed"
end
r = [StringIO.new(+"s\n"), Feed.new].first
r.gets
rx = /s/
p(~rx)
