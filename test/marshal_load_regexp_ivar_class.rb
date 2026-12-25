# spinel: not-cruby
# an instance variable the program only ever gives a Regexp cannot hold a
# record's value of another class (CRuby's can): it raises, and is not lost
class Box
  attr_reader :r
  def initialize(r) = (@r = r)
end
p Marshal.load(Marshal.dump(Box.new(/a/i))).r
["/\x06b\x00", "0", "i\x06", "\"\x06z", "T"].each do |v|
  p Marshal.load("\x04\bo:\bBox\x06:\a@r#{v}".b).r
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
