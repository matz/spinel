# gsub and gsub! with a pattern alone are Enumerators of the call
def t; p yield; rescue Exception => e; p e.class, e.message; end
t { "aaa".gsub(/a/).map(&:upcase) }
t { "aaa".gsub(/a/).with_index { |m, i| i.to_s } }
t { "abc".gsub(/./).with_index(1) { |m, i| "#{m}#{i}" } }
t { "abc".gsub("b").each { "X" } }
t { "abc".gsub(/./).to_a }
t { "abc".gsub(/./).next }
t { "abc".gsub(/./).size }
t { e = "abc".gsub(/./); [e.inspect, e.class] }
t { "abc".gsub(/(.)/).with_index.map { |m, i| [m, $1, i] } }
t { "abc".gsub(/./).each_with_index.map { |m, i| m * i } }
t { "abc".gsub(/./).each_with_object([]) { |m, a| a << m }.size }
t { s = "abc".dup; e = s.gsub(/./); s << "d"; e.to_a }
t { "abc".gsub!(/./).class }
t { s = "abc".dup; r = s.gsub!(/./).with_index { |m, i| i.to_s }; [r, s] }
t { "abc".gsub(/z/).with_index { 1 } }
t { "abc".gsub(1) }
t { "abc".gsub }
t { "abc".freeze.gsub!(/./) }
t { "abc".freeze.gsub!(/./).to_a }
t { "abc".dup.gsub!(/./).class }
t { "abc".gsub(/./).with_index { |m, i| [$~[0], m] } ; $~ && $~[0] }
t { class S2 < String; end; S2.new("ab").gsub(/a/).to_a }
t { "abc".send(:gsub, /./).to_a }
t { x = 5; ["ab"].map { |s| s.gsub(/./).with_index.map { |c, i| c + i.to_s + x.to_s } } }
