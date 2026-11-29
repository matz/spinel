# SecureRandom.rand is random_number for an Integer bound, gen_random is
# random_bytes.
require "securerandom"

v = SecureRandom.rand(10)
p v.is_a?(Integer), v >= 0 && v < 10
p Array.new(200) { SecureRandom.rand(3) }.uniq.sort
p SecureRandom.gen_random(16).bytesize
