# include? and member? on longer strings ask whether the String#upto walk
# meets the value, stopping at the first equal member; cover? and ===
# compare against the ends.
r = "a".."c"
p r.include?("bb"), r.member?("bb"), r.cover?("bb"), r === "bb"
p r.include?("b"), r.include?(""), ("a"..."c").include?("c")
p ("aa".."cc").include?("b"), ("aa".."cc").include?("bz")
p ("a".."e").include?("cc"), ("az".."bc").include?("b")
p ("1".."10").include?("5"), ("1"..."10").include?("10")
p ("A".."c").include?("_"), ("a".."zz").include?("bb")
p ("a".."zzzzz").include?("b")
p %w[a bb c].map { |s| r.include?(s) }

# CRuby 4.0.10 checks both bounds even at the inclusive upper endpoint.
# A descending range has no members. Equal bounds admit one member unless excluded.
descending = "z".."x"
p descending.include?("x"), descending.member?("x"), descending.include?("z")
p descending.cover?("x"), descending.to_a
p ("z"..."x").include?("x"), ("5".."2").member?("2")
p ("zz".."xx").include?("xx"), ("é".."ç").include?("ç")
p [descending, 1][ARGV.size].include?("x")
p ("x".."x").include?("x"), ("x"..."x").member?("x")

# A Symbol range still follows succession, even for one-byte names.
symbols = :z..:x
p symbols.include?(:x), symbols.member?(:x)
p [symbols, 1][ARGV.size].include?(:x), (:x..:z).member?(:z)
