r = Random.new(42)
expected = [r.rand(100), r.bytes(5)]
srand(42)
expected_default = Random.rand(100)
# random/formatter: the methods of Random::Formatter over the bytes of a class
require "random/formatter"
class Fixed; include Random::Formatter; def initialize; @r = Random.new(42); end; def bytes(n) = @r.bytes(n); end
f = Fixed.new
p f.hex(4).size, f.uuid =~ /\A\h{8}-\h{4}-4\h{3}-[89ab]\h{3}-\h{12}\z/, f.uuid_v7 =~ /\A\h{8}-\h{4}-7\h{3}-[89ab]\h{3}-\h{12}\z/
p f.uuid_v7(extra_timestamp_bits: 4) =~ /\A\h{8}-\h{4}-7\h{3}-[89ab]\h{3}-\h{12}\z/, f.uuid_v7(extra_timestamp_bits: 12) =~ /\A\h{8}-\h{4}-7\h{3}-[89ab]\h{3}-\h{12}\z/
begin; f.uuid_v7(extra_timestamp_bits: 13); rescue ArgumentError => e; p e.message; end
p f.alphanumeric(40) =~ /\A[A-Za-z0-9]{40}\z/, f.alphanumeric(20, chars: %w[a b]) =~ /\A[ab]{20}\z/
p f.base64(6).size, f.urlsafe_base64(5) =~ /=/, f.urlsafe_base64(5, true).size
p f.random_bytes.bytesize
xs = Array.new(300) { f.random_number(5) }; p xs.uniq.sort
p Array.new(300) { f.random_number(2..4) }.uniq.sort, Array.new(300) { f.random_number(2...4) }.uniq.sort
p Array.new(99) { f.random_number }.all? { |x| x >= 0 && x < 1 }, f.random_number(-3).class, f.random_number(1.5).class, f.random_number(1.0..2.0).between?(1, 2)
[-1, nil].each { |x| begin; p f.rand(x).class; rescue ArgumentError => e; p e.message; end }
p f.rand.class, f.rand(3).class, f.rand(0).class
p f.random_number(2**80) < 2**80
r = Random.new(42)
p [r.rand(100), r.bytes(5)] == expected
srand(42)
p Random.rand(100) == expected_default
[Random, r].each do |gen|
  p gen.hex(3).size, gen.uuid_v4.size, gen.random_bytes(4).size
  begin
    gen.rand(0)
  rescue ArgumentError => e
    puts e.message
  end
end
class Sample
  include Random::Formatter
  def bytes(n) = "\xFF".b * n
end
s = Sample.new
p s.hex(3), s.base64(2), s.urlsafe_base64(2), s.urlsafe_base64(2, true), s.uuid
p s.alphanumeric(-1), s.hex(0)
