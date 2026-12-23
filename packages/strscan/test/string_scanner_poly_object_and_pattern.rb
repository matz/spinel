# A scanner read out of a mixed container called with a pattern read out of
# one: the switch over the receiver's class left StringScanner out, as no
# binding took a boxed pattern, and the call raised NoMethodError. Each value
# picks the Regexp or the String binding, as on a typed scanner.
require "strscan"

class Reader
  def skip(pattern) = [:reader, pattern]
end

class Lines < StringScanner
end

def pick(*values) = values[ARGV.size]

ss = pick(StringScanner.new("  abc def, ghi"), 1)
p ss.skip(pick(/\s+/, 1))
p ss.check(pick(/\w/, 1)), ss.scan(pick(/\w+/, 1))
p ss.skip(pick(" ", 1)), ss.scan(pick("def", 1)), ss.scan(pick("no", 1))
p ss.match?(pick(/, /, 1)), ss.exist?(pick("ghi", 1))
p ss.check_until(pick(/g/, 1)), ss.scan_until(pick(/g/, 1))
p ss.skip_until(pick(/i/, 1)), ss.eos?

[Reader.new, Lines.new("--x"), StringScanner.new("-y")].each do |r|
  p r.skip(pick(/-+/, 1))
end

# neither a Regexp nor a String
begin
  ss.scan(pick(3, 1))
rescue TypeError => e
  puts e.message
end
begin
  ss.skip(pick(nil, 1))
rescue TypeError => e
  puts e.message
end
