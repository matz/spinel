# The receivers of Random::Formatter: Random, its instances, and classes and
# modules of the program, with their own bytes or gen_random
require "random/formatter"

class Own
  include Random::Formatter
  def bytes(n) = "\xFF".b * n
end
class Gen
  include Random::Formatter
  private
  def gen_random(n) = "A".b * n
end
module Src
  extend Random::Formatter
  def self.bytes(n) = "B".b * n
end
module Tok
  include Random::Formatter
  def token = hex(3)
end
class Mixed
  include Tok
  def bytes(n) = "C".b * n
end
class Over
  include Random::Formatter
  def random_bytes(n = nil) = "Z".b * (n || 16)
end
class Sup
  include Random::Formatter
  def bytes(n) = "A".b * n
  def hex(n = nil) = "0x" + super(n)
end

p Own.new.hex(3), Own.new.base64(2), Own.new.urlsafe_base64(2), Own.new.uuid
p Gen.new.hex(3), Gen.new.base64(2), Gen.new.uuid
p Src.hex(3), Src.uuid, Src.alphanumeric(4)
p Mixed.new.token, Mixed.new.base64(2)
p Over.new.hex(2), Over.new.base64(3)
p Sup.new.hex(2)

r = Random.new(42)
p r.hex(4).size, r.hex.size, r.hex(nil).size, r.base64.size, r.base64(4).size, r.base64(nil).size
p r.urlsafe_base64.size, r.uuid.size, r.random_bytes.bytesize, r.random_bytes(3).bytesize, r.alphanumeric(12).size
p Random.hex(4).size, Random.base64(nil).size, Random.urlsafe_base64(5).size, Random.uuid.size
p Random.random_bytes(300).bytesize, Random.alphanumeric.size, Random.uuid_v7.size

# one seed, one stream
a = Random.new(5)
b = Random.new(5)
p a.hex(8) == b.hex(8), a.uuid == b.uuid, a.alphanumeric(9) == b.alphanumeric(9)
p Random.new(5).hex(8) == Random.new(5).bytes(8).unpack1("H*")
srand(9)
x = Random.alphanumeric(6)
srand(9)
p x == Random.alphanumeric(6)
p Random.new(5).rand(1000) == Random.new(5).random_number(1000)
begin
  Random.new(5).rand(0)
rescue ArgumentError => e
  puts e.message
end

# an instance read from a mixed Array
[Random.new(1), Mixed.new].each { |g| p g.hex(2).size, g.uuid.size, g.alphanumeric(3).size }
p Random::Formatter::ALPHANUMERIC.size, Random::Formatter::ALPHANUMERIC.first(3)
p Random.new(1).is_a?(Random::Formatter)
