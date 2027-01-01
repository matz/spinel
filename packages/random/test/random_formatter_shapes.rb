# The shape of each formatter's answer, on an instance and on the class.
require "random/formatter"

r = Random.new(42)
p r.hex(4).size, r.random_bytes.bytesize, r.base64(6).size
p r.urlsafe_base64(5) =~ /\A[\w-]+\z/
p r.uuid =~ /\A\h{8}-\h{4}-4\h{3}-[89ab]\h{3}-\h{12}\z/
p r.uuid_v4 =~ /\A\h{8}-\h{4}-4\h{3}-[89ab]\h{3}-\h{12}\z/
p r.uuid_v7 =~ /\A\h{8}-\h{4}-7\h{3}-[89ab]\h{3}-\h{12}\z/
p r.alphanumeric(10) =~ /\A[A-Za-z0-9]{10}\z/
p r.alphanumeric(5, chars: %w[a b]) =~ /\A[ab]{5}\z/
p r.alphanumeric(40, chars: [*"0".."9"]) =~ /\A\d{40}\z/
p Random.hex(3).size, Random.alphanumeric.size, Random.uuid.size, Random.random_bytes(5).bytesize
p Random.base64(3).size, Random.uuid_v7(extra_timestamp_bits: 12).size
p Random::Formatter::ALPHANUMERIC.size, Random::Formatter::ALPHANUMERIC.frozen?
p Random.new.is_a?(Random::Formatter)
