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
