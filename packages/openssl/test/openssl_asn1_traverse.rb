require "openssl"

def walk(der)
  OpenSSL::ASN1.traverse(der) { |*header| p header }
rescue OpenSSL::ASN1::ASN1Error => e
  puts "#{e.class}: #{e.message}"
end

seq = OpenSSL::ASN1::Sequence.new([
  OpenSSL::ASN1::Integer.new(5),
  OpenSSL::ASN1::Sequence.new([OpenSSL::ASN1::ObjectId.new("1.2.840.113549.1.1.11"), OpenSSL::ASN1::BitString.new("\x05\xa0".b)]),
  OpenSSL::ASN1::OctetString.new("abc"),
])
p walk(seq.to_der)
p walk(seq)

# the block's parameters take the Array's elements, or the Array
OpenSSL::ASN1.traverse(seq.to_der) do |depth, offset, header_len, length, constructed, tag_class, tag|
  puts "#{depth} #{offset} #{header_len} #{length} #{constructed} #{tag_class} #{tag}"
end
OpenSSL::ASN1.traverse(OpenSSL::ASN1::Integer.new(2**70).to_der) { |header| p header }
header_length = 0
OpenSSL::ASN1.traverse(OpenSSL::ASN1::Integer.new(300).to_der) { |_depth, _offset, header_len| header_length = header_len }
p header_length

# tag classes, a high tag number, a long length, an indefinite length
walk("\xa0\x03\x02\x01\x05".b)
walk("\x5f\x21\x01\x00".b)
walk("\xc1\x00".b)
walk("\x04\x81\x80".b + "x" * 128)
walk("\x30\x80\x02\x01\x05\x00\x00".b)
walk("\x01\x01\xff".b)
walk("\x05\x00".b)
walk("\x17\x0d250101000000Z".b)

# what the decoder stops at: the header is yielded, then the error. The
# messages below are the decoder's own; libcrypto's are left to it.
walk("\x02\x01\x05\x00".b)
walk("\x01\x02\x00\x00".b)
walk("\x01\x01\x05".b + "\x00".b)
walk("\x30\x80\x02\x01\x05".b)
walk("\x00\x01\x00".b)
walk("\x30\x02\x30\x00\x00".b)

def stop(der)
  OpenSSL::ASN1.traverse(der) { |*header| p header }
  puts "no error"
rescue OpenSSL::ASN1::ASN1Error => e
  puts e.class
end
stop("".b)
stop("\x02".b)
stop("\x02\x05\x01".b)
stop("\x02\x00".b)
stop("\x30\x06\x02\x01\x05\x02\x00\x00".b)
stop("\x01\x01".b)
stop("\x06\x01\x80".b)
stop("\x02\x80".b)
stop("\x17\x02ab".b)
stop("\x0a\x00".b)
stop("\x05\x01\x00".b)
stop("\x03\x00".b)

begin
  OpenSSL::ASN1.traverse(5) { }
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

# Nesting of 3000 levels, with definite and with indefinite lengths.
def length_octets(n)
  return n.chr if n < 128
  bytes = []
  while n > 0
    bytes.unshift(n & 255)
    n >>= 8
  end
  (128 + bytes.size).chr + bytes.pack("C*")
end
definite = "\x05\x00".b
2999.times { definite = "\x30".b + length_octets(definite.bytesize).b + definite }
indefinite = ("\x30\x80".b * 2999) + "\x05\x00".b + ("\x00\x00".b * 2999)
[definite, indefinite].each do |der|
  count = 0
  deepest = 0
  last = nil
  OpenSSL::ASN1.traverse(der) do |depth, offset, header_len, length, constructed, tag_class, tag|
    count += 1
    deepest = depth if depth > deepest
    last = [depth, offset, header_len, length, constructed, tag_class, tag]
  end
  p [der.bytesize, count, deepest, last]
end


# A constructed universal tag 0 ends an indefinite length as an
# end-of-contents does.
["30802000", "3080200000", "308020800000", "30802080000000", "3080a0000000", "20800000", "30800500"].each do |hex|
  seen = []
  begin
    OpenSSL::ASN1.traverse([hex].pack("H*")) { |*header| seen << header }
    p [hex, seen]
  rescue OpenSSL::ASN1::ASN1Error => e
    p [hex, e.class, e.message[0, 40], seen.size]
  end
end

# A time whose digits are no date.
["170d3939313333313233353935395a", "170d3939313233313233353935395a", "180f32303236303233303030303030305a"].each do |hex|
  seen = 0
  begin
    OpenSSL::ASN1.traverse([hex].pack("H*")) { seen += 1 }
    p [hex, seen]
  rescue OpenSSL::ASN1::ASN1Error => e
    p [hex, e.class, seen]
  end
end
