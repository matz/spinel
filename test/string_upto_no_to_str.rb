# A limit of String#upto whose class has no to_str (or one answering
# another kind) raises CRuby's TypeError where the call runs, and the
# lines before it run.
class Nope
end

class Wrong
  def to_str = 1
end

puts "before"
begin
  "a".upto(Nope.new) { |s| puts s }
rescue TypeError => e
  puts e.message
end
begin
  "a".upto(Wrong.new) { |s| puts s }
rescue TypeError => e
  puts e.message
end
begin
  p "a".upto(Nope.new).to_a
rescue TypeError => e
  puts e.message
end
puts "after"
