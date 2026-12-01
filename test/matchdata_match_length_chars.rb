# MatchData#match_length counts characters, as begin, end and offset do;
# a binary String's counts bytes.
m = "あいう".match(/(い)(x)?/)
p m.match_length(1)
p m.match_length(0)
p m.match_length(2)
n = "aéb".match(/(?<mid>é)/)
p n.match_length(:mid)
p n.match_length("mid")
b = "\xE3\x81\x82".b.match(/(.)/n)
p b.match_length(1)
p "xàéy".match(/x(.+)y/).match_length(1)
