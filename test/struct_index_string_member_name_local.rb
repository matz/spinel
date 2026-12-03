# Struct#[] with a member name that is not a literal: a String held in a
# local or computed by an expression finds the member as a literal does.
S = Struct.new(:clock, :radio)
s = S.new(1, 2)
n = "radio"
p s["radio"]
p s[n]
s[n] = 5
p s.dig(n)
p s[n]
p s[(0; "clock")]
m = :clock
p s[m]
i = -1
p s[i]
names = ["clock", "radio"]
names.each { |k| p s[k] }
bad = "nope"
p((s[bad] rescue $!.message))
p((s[bad] rescue $!.class))
far = 5
p((s[far] rescue $!.message))
