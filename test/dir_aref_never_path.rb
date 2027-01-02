# `v[0...n]` where v may be Dir: the class takes no Range or Integer, so its arm gives the value no Array.
class Box
  def initialize(v) = @v = v
  def to_s = @v
end
module F
  #: (untyped, String) -> String?
  def self.cut(input, tail)
    s = input.to_s
    s.length > 3 ? s[0...3].concat(tail) : s
  end
end
p F.cut(Box.new("abcdef"), "...")
begin
  F.cut(Box.new(String), "...")
rescue NoMethodError => e
  puts e.message
end

def head(s, n) = s[0...n].concat("!")
def at(s) = s[1]
[+"abcdef", Dir].each do |k|
  puts head(k, 3)
rescue => e
  puts "#{e.class}: #{e.message}"
end
[+"abcdef", Dir].each do |k|
  p at(k)
rescue => e
  puts "#{e.class}: #{e.message}"
end
begin
  Dir[0..(puts "bound"; 1)]
rescue TypeError => e
  puts e.message
end
p Dir["test/dir_aref_never_path.r?"].length <= 1
