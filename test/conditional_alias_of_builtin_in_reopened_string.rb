# An alias of a builtin's method written under a run-time condition in a
# reopened String: made when the branch runs, absent when it does not, and
# the builtin's method under the new name even when the class then
# redefines the old one.
class String
  alias saved_unpack1 unpack1 unless ARGV.size > 99
  def unpack1(format, offset: 0) = nil
end
p "AB".saved_unpack1("C", offset: 1)
p "AB".saved_unpack1("C")
p "AB".unpack1("C")

class String
  alias su upcase unless ARGV.size > 99
  if ARGV.size < 99
    alias sd downcase
  end
  alias never_made upcase if ARGV.size > 99
end
p "ab".su
p "AB".sd
begin
  "ab".never_made
rescue NoMethodError => e
  puts e.message
end
