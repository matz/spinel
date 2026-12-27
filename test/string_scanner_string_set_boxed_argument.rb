# StringScanner#string= handed a value only the run knows to be a String, in a method that keeps the scanner
require "strscan"
class S
  def initialize(s)
    @scanner = StringScanner.new(s)
  end
  def conv(x) = ARGV.empty? ? x.upcase : 3
  def other(x) = ARGV.empty? ? 3 : x
  def none(x) = ARGV.empty? ? nil : x
  def set
    @scanner.string = conv(@scanner.rest)
    1
  end
  def bad
    @scanner.string = other(@scanner.rest)
  rescue TypeError => e
    p e.message
  end
  def bad2
    @scanner.string = none(@scanner.rest)
  rescue TypeError => e
    p e.message
  end
  def share
    s = conv(@scanner.rest)
    @scanner.string = s
    s << "!"
    p @scanner.string
  end
  def rest = @scanner.rest
end
s = S.new("abc")
s.set
p s.rest
s.bad
s.bad2
s.share
p s.rest
