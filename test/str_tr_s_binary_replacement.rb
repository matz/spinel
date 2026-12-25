# String#tr_s with a BINARY replacement answers as String#tr does: the
# replacement's bytes as they are in a BINARY String, or CRuby's
# Encoding::CompatibilityError beside characters past ASCII.
def show(s) = puts("#{s.encoding} #{s.bytes.inspect}")
def try
  show yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

hi = "\xFF".b
two = "\xFE\xFF".b
["abbc", "hello", "", "aabbccdd"].each do |s|
  ["b", "a-c", "^b", "bb"].each do |from|
    [hi, two, "x".b, "x", ""].each do |to|
      try { s.tr(from, to) }
      try { s.tr_s(from, to) }
    end
  end
end
try { "é-b".tr("b", hi) }
try { "é-b".tr_s("b", hi) }

# past the 1,024 bytes the squeeze keeps on the C stack
long = ("a" + "b" * 700) * 2
show long.tr_s("b", hi)
show long.tr_s("b", "x")

# characters past ASCII, a long set of them and a negated one
p "ααβa".tr_s("α-ω", "x"), "bbca".tr_s("^a", "é"), "ααββγa".tr_s("α-ω", "αβ")
p "ααβa".tr_s("α", ""), "aabb".tr_s("a", "")

# a set past ASCII: a BINARY one leaves the encoding alone until it replaces
# something, a UTF-8 one is incompatible with the replacement
["hello", "", "\0", "\0\0", "a\0", "\0a"].each do |s|
  ["\xFE".b, "l\xFE".b, "é", "lé", "b", "b".b, "\0"].each do |from|
    try { s.tr(from, hi) }
    try { s.tr_s(from, hi) }
    m = +""
    m << s
    begin
      r = m.tr_s!(from, hi)
      puts "#{r.nil?} #{m.encoding} #{m.bytes.inspect} #{m.valid_encoding?}"
    rescue => e
      puts e.class
    end
  end
end

# handle-backed tr!/tr_s! preserve BINARY encoding, bytes, and valid_encoding?
["abbc", "hello", "", "\0"].each do |s|
  m1 = +""
  m1 << s
  r1 = m1.tr!("b", hi)
  puts "tr! #{r1.nil?} #{m1.encoding} #{m1.bytes.inspect} #{m1.valid_encoding?}"
  m2 = +""
  m2 << s
  r2 = m2.tr_s!("b", hi)
  puts "tr_s! #{r2.nil?} #{m2.encoding} #{m2.bytes.inspect} #{m2.valid_encoding?}"
end

# chained handle writeback also preserves BINARY encoding
ch = +""
ch << "abbc"
ch.tr!("a", "a").tr_s!("b", hi)
puts "chain #{ch.encoding} #{ch.bytes.inspect} #{ch.valid_encoding?}"

# statement-form handle tr! preserves BINARY encoding
st = +""
st << "abbc"
st.tr!("b", hi)
puts "stmt #{st.encoding} #{st.bytes.inspect} #{st.valid_encoding?}"

# boxed / polymorphic receivers preserve BINARY encoding
arr = [+"abbc", +"abbc", 1]
x0 = arr[0]
x1 = arr[1]
x0.tr!("b", hi)
x1.tr_s!("b", hi)
puts "poly_tr #{x0.encoding} #{x0.bytes.inspect} #{x0.valid_encoding?}"
puts "poly_trs #{x1.encoding} #{x1.bytes.inspect} #{x1.valid_encoding?}"

class MyTrStr < String; end
ms = MyTrStr.new("abbc")
ms.tr_s!("b", hi)
puts "sub #{ms.encoding} #{ms.bytes.inspect} #{ms.valid_encoding?}"

arr2 = [+"abbc", 1]
g = arr2[0]
if g.is_a?(String)
  g.tr_s!("b", hi)
end
puts "guard #{g.encoding} #{g.bytes.inspect} #{g.valid_encoding?}"

# US-ASCII receiver with no match keeps US-ASCII encoding tag (Spinel's String#encoding
# reports UTF-8 for US-ASCII handles, so check dedup identity against UTF-8, ASCII-8BIT, and Symbol#name)
ua = +""
ua << "hello"
ua.force_encoding("US-ASCII")
ur = ua.tr!("x", "é")
puts "usascii #{ur.nil?} #{(-ua).equal?(-"hello")} #{(-ua).equal?(-"hello".b)} #{(-ua).equal?(:hello.name)} #{ua.valid_encoding?}"

# US-ASCII receiver with high bytes preserves US-ASCII tag on self-replace and cross-replace
us_hi = +""
us_hi << "\xC3\xA9"
us_hi.force_encoding("US-ASCII")
us_hi.replace(us_hi)
puts "usascii_replace #{(-us_hi).equal?(-"\xC3\xA9")} #{(-us_hi).equal?(-"\xC3\xA9".b)} #{us_hi.bytes.inspect}"

bin_s = +"abc".b
bin_s.replace(us_hi)
puts "bin_replace_usascii #{(-bin_s).equal?(-"\xC3\xA9")} #{(-bin_s).equal?(-"\xC3\xA9".b)} #{(-bin_s).equal?(-us_hi)} #{bin_s.bytes.inspect}"

bin_s2 = +"abc".b
bin_s2.replace(ua)
puts "bin_replace_usascii_a7 #{(-bin_s2).equal?(-"hello")} #{(-bin_s2).equal?(-"hello".b)} #{(-bin_s2).equal?(:hello.name)}"

# US-ASCII receiver promoted to UTF-8 on non-ASCII tr! replacement
ua2 = +""
ua2 << "hello"
ua2.force_encoding("US-ASCII")
ua2.tr!("h", "é")
puts "usascii_tr_utf8 #{(-ua2).equal?(-"éello")} #{ua2.valid_encoding?}"

# tr_s! counts the change of encoding, tr! only a replaced character
p (+"hello").tr!("b", hi), (+"hello").tr_s!("b", hi).nil?
p (+"hello").tr_s!("b", "x"), (+"abba").tr_s!("b", "b"), (+"").tr_s!("b", hi)
