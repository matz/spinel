# `&x` of a value that may be an object with no to_proc (made through a
# Class value that may be nil), on count(v), which leaves the block unused:
# CRuby converts it ahead of the call and raises TypeError. A value that
# converts (a Proc, a Method, an object with to_proc) is called as before.
class Plain; end
class ToP
  def to_proc = proc { |x| x * 10 }
end
k = Plain
k = nil if ARGV.size > 99
begin
  p [5, 6].count(6, &k.new)
rescue TypeError => e
  puts e.message
end
k2 = Object
k2 = nil if ARGV.size > 99
begin
  p [5, 6].count(6, &k2.new)
rescue TypeError => e
  puts e.message
end
vals = [proc { |x| x + 1 }, ToP.new, 3.method(:+), Plain.new]
vals.each do |v|
  begin
    p [1, 2].map(&v)
  rescue TypeError => e
    puts e.message
  end
end
m = [ToP, Plain][ARGV.size]
begin
  p [5, 6].count(5, &m.new)
rescue TypeError => e
  puts e.message
end
