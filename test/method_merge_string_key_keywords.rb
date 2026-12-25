# A Method of Hash#merge! called with a keyword argument whose key is a
# String merges it, through a copy of an ivar or of a parameter.
class Tagged
  def initialize(input_data)
    @data = input_data.dup
  end

  def data
    hash = @data.dup
    hash.method(:merge!).call("ack-nonce" => 7)
  end
end
p Tagged.new({ "note" => "left" }).data

def merged(d)
  h = d.dup
  h.method(:merge!).call({ "k" => 7 })
end
p merged({ "a" => "b" })

