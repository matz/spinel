# MatchData#values_at with a Range on a MatchData held in a boxed slot: the
# run of groups the Range covers.
m = /(...)(...)(...)/.match("foobarbaz")
m = nil if ARGV.size > 99
p m.values_at(1..2)
p m.values_at(2..)
p m.values_at(0, 1..1, 3)
p m.values_at(..1)
p m.values_at(2...3, -1)
p m.values_at(1..5)
