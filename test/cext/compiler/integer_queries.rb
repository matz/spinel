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
[0, 1, -1, 255, -256, 2**64 - 1, 2**64, -(2**71)].each do |n|
  p [1, 7, 8, 32].map { |bits| q.words(n, bits) }
end
