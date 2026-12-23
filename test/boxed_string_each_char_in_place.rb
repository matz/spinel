# each_char, each_byte, each_codepoint and each_grapheme_cluster on a String
# whose class is known only at run time walk it in place, as on a typed one:
# they listed every character first, so a block that leaves at the first cost
# the whole String each time.
def chars(s) = s.each_char { |c| break c if c != "é" }
def bytes(s) = s.each_byte { |c| break c if c > 1 }
def cps(s) = s.each_codepoint { |c| break c if c > 1 }
def graphemes(s) = s.each_grapheme_cluster { |c| break c }
def all_chars(s) = [].tap { |a| s.each_char { |c| a << c } }
def all_bytes(s) = [].tap { |a| s.each_byte { |c| a << c } }
def all_cps(s) = [].tap { |a| s.each_codepoint { |c| a << c } }
def all_graphemes(s) = [].tap { |a| s.each_grapheme_cluster { |c| a << c } }
def count(s)
  n = 0
  s.each_char { n += 1 }
  s.each_byte { n += 10 }
  s.each_codepoint { n += 100 } if s.valid_encoding?
  n
end

long = "éa" * 100_000
[long, "xyz", 5].each do |v|
  begin
    200.times { chars(v); bytes(v); graphemes(v) }
    p chars(v), bytes(v), cps(v), graphemes(v)
  rescue NoMethodError => e
    puts e.message
  end
end
["", "aé\u3042😀", "\xffa\xc3", "a\0b", "\xe3\x81".b, "e\u0301x\r\n".freeze, nil].each do |v|
  begin
    p all_chars(v), all_bytes(v), count(v)
    p all_graphemes(v) if v.valid_encoding?
    p all_chars(v).map(&:encoding).uniq
  rescue NoMethodError => e
    puts e.message
  end
end
[+"aé", +"ab", :no].each do |v|
  begin
    p all_cps(v)
  rescue NoMethodError => e
    puts e.message
  end
end

# the characters are those at the call, the bytes those of each turn; the call
# answers the receiver, as the block left it
def grow_chars(s)
  n = 0
  r = s.each_char { |c| s << c.upcase; n += 1 }
  [n, r, r.equal?(s)]
end
def grow_bytes(s)
  n = 0
  r = s.each_byte { |c| s << "z" if n < 3; n += 1 }
  [n, r, r.equal?(s)]
end
def grow_cps(s)
  n = 0
  r = s.each_codepoint { |c| s << "z" if n < 3; n += 1 }
  [n, r, r.equal?(s)]
end
def clear_walk(s)
  n = 0
  s.each_byte { n += 1; s.clear }
  s.each_char { n += 10; s.clear }
  n
end
[+"aéb", +"abc", 1].each do |v|
  begin
    p grow_chars(v), grow_bytes(v), grow_cps(v), clear_walk(v)
  rescue NoMethodError => e
    puts e.message
  end
end

# each element is a String of its own
def keep(s) = [].tap { |a| s.each_char { |c| a << (c << "!") } }
p keep("abé")
p (keep(3) rescue "no")
