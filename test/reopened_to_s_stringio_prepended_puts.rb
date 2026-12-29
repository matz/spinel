# A module prepended into StringIO sees the values a write gets, as they are.
class Integer; def to_s(*) = "I"; end
require "stringio"
module P
  def puts(*a) = super(*a.map { |v| v.inspect })
end
StringIO.prepend P
o = StringIO.new
o.puts 9
p o.string
