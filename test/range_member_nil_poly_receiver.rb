# Range#member? and #include? on a Range read out of a mixed Hash,
# asked about a value that is not linear: (nil..nil) raises CRuby's
# TypeError, a bounded Range answers false.
def chk
  yield
rescue TypeError => e
  puts e.message
end
r = { k: (nil..nil), j: :emi }[:k]
chk { p r.member?(nil) }
chk { p r.include?(nil) }
chk { p r.member?("a") }
chk { p r.member?(:a) }
chk { p r.member?([]) }
chk { p r.member?(1) }
x = [nil, "a", 1][ARGV.size]
chk { p r.member?(x) }
s = { k: (1..5), j: :emi }[:k]
chk { p s.member?(nil) }
chk { p s.member?("a") }
chk { p s.member?(3) }
f = { k: (1.0..5.0), j: :emi }[:k]
chk { p f.member?(nil) }
chk { p f.member?("a") }
chk { p f.member?(3) }
