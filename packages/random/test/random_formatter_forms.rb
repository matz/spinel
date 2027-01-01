# Random::Formatter on a Random, on the Random class, and in a class of the
# program's own that supplies bytes and random_number; CRuby's errors.
require "random/formatter"

# A class of the program's own that supplies bytes, as the spec's object does
class ZeroGen
  include Random::Formatter
  def bytes(n) = "\x00".b * n
  def random_number(n) = 0
end
z = ZeroGen.new
p z.hex(3), z.random_bytes(2).bytes, z.uuid, z.alphanumeric(5), z.alphanumeric(3, chars: %w[x y])

r = Random.new(7)
p r.hex.size, r.alphanumeric =~ /\A[A-Za-z0-9]{16}\z/

Random.srand(11); a = [Random.hex, Random.uuid, Random.alphanumeric(4)]
Random.srand(11); p a == [Random.hex, Random.uuid, Random.alphanumeric(4)]

class Label
  def initialize(s) = @s = s
  def to_s = @s
end
p z.alphanumeric(2, chars: [Label.new("ab"), Label.new("cd")])

[-> { r.alphanumeric("10") }, -> { r.hex(-1) }, -> { r.uuid_v7(extra_timestamp_bits: 13) }].each do |l|
  begin
    p l.call
  rescue ArgumentError => e
    p [e.class, e.message]
  end
end
p r.alphanumeric(0), r.alphanumeric(-3), r.hex(2.7).size
p r.uuid_v7(extra_timestamp_bits: 12) =~ /\A\h{8}-\h{4}-7\h{3}-[89ab]\h{3}-\h{12}\z/
p r.uuid_v7(extra_timestamp_bits: 5) =~ /\A\h{8}-\h{4}-7\h{3}-[89ab]\h{3}-\h{12}\z/
p r.urlsafe_base64(16, true).end_with?("=="), Random.urlsafe_base64(16).size
# (the part of the millisecond is scaled: no value of it may overflow, in a 32-bit program too)
p Array.new(40) { r.uuid_v7(extra_timestamp_bits: 12) }.all? { |u| u.size == 36 }
