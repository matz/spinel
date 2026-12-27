# A gets on a receiver that is a StringIO or a class with a gets of its own,
# in a method that reads $_: the StringIO's sets $_.
require "stringio"
class Feed
  def gets = "feed"
end
r = [StringIO.new(+"s\n"), Feed.new].first
r.gets
p $_
