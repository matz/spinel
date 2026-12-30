# c-scale: 1.1
# json's generator reads its options' :as_json and calls to_proc on it. A
# Symbol under any other key of any Hash was counted as one it may read, and
# the proc then sent every name of the program (2.45).
require "json"
class M
  attr_reader :h
  def initialize(h) = @h = h
end
class N
  attr_reader :h
  def initialize(h) = @h = h
end
def make(k, h) = k.new(h)
ks = [M, N]
o = make(ks[ARGV.size], { status: "queued" })
o = make(ks[ARGV.size], { status: :queued }) #+
p o.h
puts JSON.generate({ "a" => [1, 2] })
