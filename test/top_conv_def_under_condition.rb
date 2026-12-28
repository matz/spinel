# A top-level #to_path or #to_int under a condition is Object's private
# method once the branch ran: File.basename and Array#[] of any object
# call it, and before (or without) the run they raise CRuby's TypeError.
unless ARGV.any? then def to_path = "/x/top_path" end
if ARGV.size > 5 then def to_int = 1 end
class Bar; end
class Qux; end
p File.basename(Bar.new)
begin
  [10, 20][Qux.new]
rescue TypeError => e
  p e.message
end
class Baz; def go = to_path; end
p Baz.new.go
p File.basename(Baz.new)
