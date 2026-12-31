# spinel: int64
require_relative "integer_queries"

q = IntegerQueries
[2**62, -(2**62) - 1, 2**63 - 1, -(2**63), 2**63, 2**64 - 1, 2**64, -(2**63) - 1, -(2**64), 2**71, 10**30,
 -(10**30), -(2**65)].each do |n|
  p q.size_of(n)
  %i[to_ll to_ull].each do |m|
    p q.public_send(m, n)
  rescue RangeError => e
    p e.message
  end
end
[1, 2**70, "x", 1.5, nil].each do |v|
  calls = 0
  p [q.integer? { calls += 1; v }, calls]
end
[1, 1.5, nil].each do |v|
  calls = 0
  p [q.float? { calls += 1; v }, calls]
end
[0, 1, -1, 255, -256, 2**64 - 1, 2**64, -(2**71)].each do |n|
  p [1, 7, 8, 32].map { |bits| q.words(n, bits) }
end
p q.words(1, 0)
