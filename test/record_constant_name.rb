S = { k: Struct.new(:a, :b), j: :x }[:k]
p S.new(1)
records = [Struct.new(:v), 0]
p records.first.new(3)
R = records.first
p R.name
p R.new(4)
AliasR = R
p AliasR.new(5)
D = { key: Data.define(:x), other: :x }[:key]
p D.new(6)
