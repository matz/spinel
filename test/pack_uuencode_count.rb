# pack("u") takes its count as the bytes each line holds
%w[u u0 u1 u2 u3 u4 u7 u45 u46 u47 u48 u100 u200 u*].each { |f| p [f, ["abcdefghijklmnopqrstuvwxyz" * 5].pack(f)] }
p ["abcdefg"].pack("u3")
p ["abcdefghijklm"].pack("u7").unpack("u")
p [""].pack("u7")
