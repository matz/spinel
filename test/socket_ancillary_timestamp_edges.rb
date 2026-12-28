# spinel: int64
# spinel: linux -- the timestamps are Linux's struct timeval and struct timespec, of two 64-bit fields
# Socket::AncillaryData#timestamp and #inspect of a payload whose microseconds are out of a second's range
require "socket"
A = Socket::AncillaryData
[[1, 0], [1, 999_999], [1, 1_000_000], [1, -1], [0, -1_500_000], [0, 2**63 - 1], [0, -2**63], [-5, 250_000]].each do |sec, usec|
  d = A.new(:INET, :SOCKET, :TIMESTAMP, [sec, usec].pack("q2"))
  t = d.timestamp
  p [t.to_i, t.nsec]
  puts d.inspect[/\.-?\d+>?\z/]
end
