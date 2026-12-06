# spinel: int64
# Range#step(n) on a String Range walks by succ for a Fixnum n only: a step
# of 0 or less yields the first member alone (where it raised "step can't
# be 0"), and an Integer past the Fixnums is added to the String, CRuby's
# TypeError (where the walk answered the first member).
def a(x) = x
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
t { ("a".."c").step(4611686018427387904).first(3) }
t { a(("a".."c")).step(a(4611686018427387904)).first(3) }
t { ("a".."c").step(-4611686018427387905).to_a }
t { ("a".."c").step(4611686018427387903).to_a }
t { ("a".."c").step(-4611686018427387904).to_a }
t { a(("a".."c")).step(a(-1)).first(3) }
t { ("a".."c").step(-1).first(3) }
t { ("a".."e").step(-2).to_a }
t { ("c".."a").step(-1).to_a }
t { ("a".."c").step(0).to_a }
t { ("a"..."c").step(0).to_a }
t { ("a".."e").step(2).to_a }
t { ("a".."e").step(a(2)).to_a }
t { (:a..:c).step(4611686018427387904).to_a }
t { (:a..:c).step(-1).to_a }
t { ("a".."c") % 4611686018427387904 }
t { (("a".."e") % 2).to_a }
t { x = []; ("a".."c").step(-1) { |s| x << s }; x }
t { x = []; ("a".."e").step(2) { |s| x << s }; x }
t { x = []; ("a".."c").step(4611686018427387904) { |s| x << s }; x }
