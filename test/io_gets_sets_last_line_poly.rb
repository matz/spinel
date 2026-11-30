# gets / readline on a receiver that is a StringIO or a File set $_ on either
# arm, as CRuby's do.
require "stringio"

r = [StringIO.new(+"poly\n"), File.open(__FILE__)].first
r.gets
p $_
r = [StringIO.new(+"a"), File.open(__FILE__)].last
r.readline
p $_
f = File.open(__FILE__)
f.gets(chomp: true)
p $_
f.read
begin
  f.readline
rescue EOFError => e
  p e.message
end
p $_

# a helper's gets, in a method that does not read $_, leaves the caller's
def first_line(io) = io.gets
$_ = "kept"
first_line(File.open(__FILE__))
p $_
