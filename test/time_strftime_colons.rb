# The colons of a Time#strftime directive: one to three before `z`, four that
# CRuby reads and goes on from (`%::::H` is `%H`), and the tokens it copies as
# written, after which a `%` starts a directive of its own.
t = Time.utc(2001, 2, 3, 4, 5, 6)
def show(t, f)
  p [f, t.strftime(f)]
rescue ArgumentError => e
  puts e.message
end
(0..9).each { |n| ["z", "H", "d", "Y", "b", "y", "-H", "10H", "Ey", "Q", "% ", "%"].each { |d| show(t, "%" + ":" * n + d) } }
["%5::::H", "%-::::H", "a%::::", "%:::::::", "%::::", "%:::::", "%::::Ob", "%::::-::::H", "%::::5Y", "%:%d", "%::%:%Y", "%E%d", "%EQ%d", "a%", "%5", "%-", "%E", "%::::-5:z", "%_10:::z"].each { |f| show(t, f) }
