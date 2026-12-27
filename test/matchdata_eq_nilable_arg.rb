# MatchData#== and #eql? with an argument that may be nil or another type:
# equal where it holds an equal MatchData.
m1 = "abc".match(/b/)
m3 = "abc".match(/b/)
m4 = "abc".match(/c/)
p m1.eql?(m3), m1 == m3, m1 == m4, m1.eql?(nil), m1 == 1, m1 == [m3, 1].first
m3 = nil if ARGV.size > 99
m4 = 2 if ARGV.size > 99
