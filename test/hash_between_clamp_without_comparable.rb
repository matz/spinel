# A Hash has between? and clamp only when the program mixes Comparable into
# Hash. A between? or clamp the program gives another builtin class does
# not give them to Hash: they raise NoMethodError, where the boxed call
# compared the Hashes and raised ArgumentError.
class String
  def between?(a, b) = :str
end
class Integer
  def clamp(a, b) = :int
end
h = [{a: 1}, 1].first
t = {a: 1}
[-> { h.between?({}, {a: 1, b: 2}) }, -> { h.clamp({}, {a: 1, b: 2}) },
 -> { t.between?({}, {a: 1, b: 2}) }, -> { t.clamp({}, {a: 1, b: 2}) },
 -> { "b".between?("a", "c") }, -> { 3.clamp(1, 2) }].each do |f|
  begin
    p f.call
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end
