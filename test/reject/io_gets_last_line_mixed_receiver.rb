# A gets on a receiver that is a StringIO or a class with a gets of its own,
# in a method that reads $_: the StringIO's would set $_ in CRuby and does
# not here, so the call is refused rather than read a stale $_.
require "stringio"
class Feed
  def gets = "feed"
end
r = [StringIO.new(+"s\n"), Feed.new].first
r.gets
p $_
