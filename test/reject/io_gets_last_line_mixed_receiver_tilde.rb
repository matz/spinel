# The same mixed receiver, in a method whose only read of $_ is a ~ on a
# Regexp: the ~ matches $_, so the call is refused as for a $_ read, rather
# than match a line the gets did not set.
require "stringio"
class Feed
  def gets = "feed"
end
r = [StringIO.new(+"s\n"), Feed.new].first
r.gets
rx = /s/
p(~rx)
