# chars, bytes, codepoints and grapheme_clusters with a block on a boxed
# receiver yield each element and answer the receiver.
def pick(o, m)
  case m
  when 1 then o.chars { |c| p c }
  when 2 then o.bytes { |c| p c }
  when 3 then o.codepoints { |c| p c }
  else o.grapheme_clusters { |c| p c }
  end
end
def run(o, n)
  1.upto(n) do |m|
    begin
      p pick(o, m)
    rescue NoMethodError => e
      puts e.message
    end
  end
end
run("ab", 4)
run([1], 3)
class Object
  def own_chars = chars { |c| p c }
  def own_bytes = self.bytes { |c| p c }
end
p "xy".own_chars
p "xy".own_bytes
p "xy".own_chars.size
begin
  1.own_chars
rescue NoMethodError => e
  puts e.message
end
