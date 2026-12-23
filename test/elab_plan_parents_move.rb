# A call in the block of an iterator on a value of no fixed class, beside a
# class of the program's with its own []= (a parsed JSON document's pairs
# copied into a Hash). Whether the call runs in a block the record keeps is asked
# inside the call plan's frame, which places nodes as it reads a block's run or
# makes its run points and so moves its parents: a climb that held the parents
# it read before then read freed memory (`make elab-move-san-test` moves them at
# every placement).
require "json"

class Box
  def initialize = @h = {}
  def []=(k, v)
    @h[k] = v
  end
  def [](k) = @h[k]
end

module Cast
  def self.hash(v)
    out = {}
    case v
    when Hash then v.each { |k, x| out[k.to_s] = x }
    end
    out
  end
end

b = Box.new
b[:a] = 1
p Cast.hash(JSON.parse('{"a":1,"b":[2]}'))
p Cast.hash(JSON.parse("[1]"))
p b[:a]
