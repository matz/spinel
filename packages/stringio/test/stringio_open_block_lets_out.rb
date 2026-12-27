# StringIO.open with a block: once the block ends the StringIO is closed and
# holds no String, as CRuby's, which a program sees only where the block lets
# the StringIO out.
require 'stringio'
kept = nil
r = StringIO.open(+"abc") { |io| kept = io; io.read(1) }
p r
p kept.closed?
p kept.string
p kept.size
begin
  kept.read
rescue IOError => e
  puts "IOError: #{e.message}"
end
out = StringIO.open(+"def") { |io| io.write("Z"); io }
p out.string
copy = nil
StringIO.open(+"ghi") { |io| copy = io.dup }
p copy.string
# a block that lets nothing out answers as before
p StringIO.open(+"jkl") { |io| io.string }
p StringIO.open(+"mno") { |io| io.read }
