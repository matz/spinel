# Tempfile#open answers the File it opened, not the Tempfile.
require "tempfile"

t = Tempfile.new("foo")
t.write("ab")
t.close
f = t.open
p f.class
p f.path == t.path
p f.equal?(t.to_io)
p t.closed?
p f.read
t.close!
