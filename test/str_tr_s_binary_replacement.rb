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
      p m.tr_s!(from, hi).nil?
    rescue => e
      puts e.class
    end
  end
end

# tr_s! counts the change of encoding, tr! only a replaced character
p (+"hello").tr!("b", hi), (+"hello").tr_s!("b", hi).nil?
p (+"hello").tr_s!("b", "x"), (+"abba").tr_s!("b", "b"), (+"").tr_s!("b", hi)
