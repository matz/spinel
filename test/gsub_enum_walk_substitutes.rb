# A walk of a blockless gsub or gsub! is the substitution, whatever walks it: each match is replaced by what the
# walk answers for it, nil from every consumer but each and its kin. The Enumerator walked matches laid out when it
# was made, and no walk but each and with_index changed the receiver.
s = +"hello"
p s.gsub!("l").to_a, s
s = +"banana"
p s.gsub!(/an/).map { |m| m.upcase }, s
s = +"hello"
p s.gsub!("l").inject { |a, m| a + m }, s
s = +"hello"
p s.gsub!("l").with_index(1).to_a, s
s = +"hello"
s.gsub!(/l/).each_slice(2) { |m| p m }
p s
s = +"hello"
p s.gsub!(/z/).to_a, s

# a walk that stops early leaves the receiver as it is
s = +"hello"
p s.gsub!("l").first, s.gsub!("l").include?("l"), s

# #next: the substitution ends with the walk, and #feed is the replacement
e = s.gsub!("l")
p e.next, e.next, s
begin
  e.next
rescue StopIteration => x
  p x.result, s
end
e = "abc".gsub("b")
e.next
e.feed "Q"
p loop { e.next }

# the receiver and the pattern are read when the walk starts
s = +"hello"
e = s.gsub!("l")
s << "ll"
p e.to_a, s
s = +"hello"
e = s.gsub!("l")
s.freeze
begin
  e.to_a
rescue FrozenError => x
  p x.class
end
s = +"hello"
e = s.gsub!("l")
e.next
s << "x"
begin
  e.next
rescue RuntimeError => x
  p x.message
end
class Pat
  def to_str = "l"
end
s = +"hello"
p s.gsub!(Pat.new).to_a, s

# a block runs between the steps: it reads its own match and the receiver as it was
s = +"hello"
p s.gsub!(/[el]/).map { [$~.begin(0), s.size] }, s
p "k=v;a=b".gsub(/(\w)=(\w)/).with_index.map { |_, i| [$1, $2, i] }
s = +"hello"
p s.gsub(/l/).map { |m| s.freeze; m }, s.frozen?
b = "\xC3a\xA9".b
p b.gsub("a").map { |m| m.size }

s = +"abc"
begin
  s.gsub!(/./).each_slice(0) { |m| p m }
rescue ArgumentError => x
  p x.message, s
end
p "0.1 0.2 0.3".gsub(/\S+/).sum { |m| m.to_f }
s = +"abc"
s.gsub!(/./).zip(1..3) { |m, i| p [m, i] }
p s
n = 0
p "abc".gsub(/./).map { |m| n += 1; redo if n == 2; m.upcase }

# with_index over with_index: the last block's answers are the replacements
p "hello".gsub(/l/).with_index(1).with_index(5) { |_, i| i.to_s }

# a receiver or a pattern known only at run time
s = [+"hello", 3][ARGV.size]
p s.gsub!([/l/, "l"][ARGV.size]).to_a, s

# a String a proc captured is frozen from inside it
s = +"hello"
q = proc { s.freeze; s.frozen? }
p q.call
