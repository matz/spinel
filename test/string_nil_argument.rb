# a String argument that is nil at run time is a TypeError, not a call that changes nothing or matches
def t
  p yield
rescue TypeError => e
  puts e.message
rescue NoMethodError => e
  puts e.message
end
m = ARGV.size > 5 ? "b" : nil
n = [nil, "b"][0]
s = "abcb".dup
[m, n].each do |k|
  t { s.match(k) }
  t { s.match?(k) }
  t { s.match(k, 1) }
  t { s.delete(k) }
  t { s.delete("a", k) }
  t { s.delete_prefix(k) }
  t { s.delete_suffix(k) }
  t { s.squeeze(k) }
  t { s.tr(k, "x") }
  t { s.tr("a", k) }
  t { s.tr_s(k, "x") }
  t { s.tr_s("a", k) }
  t { s.center(9, k) }
  t { s.ljust(9, k) }
  t { s.rjust(9, k) }
  t { s.count(k) }
  t { s.dup.delete!(k) }
  t { s.dup.delete_prefix!(k) }
  t { s.dup.delete_suffix!(k) }
  t { s.dup.squeeze!(k) }
  t { s.dup.tr!(k, "x") }
  t { s.dup.tr_s!("a", k) }
  t { [s, 1][0].delete(k) }
  t { [s, 1][0].match?(k) }
end
# the values that are there
q = ARGV.size > 5 ? nil : "b"
p s.match(q), s.match?(q), s.delete(q), s.delete_prefix(q), s.delete_suffix(q), s.squeeze(q), s.tr(q, "x")
p s.squeeze
gone = ["abcb"][5]
t { gone.match(m) }
t { gone.match?(m) }
