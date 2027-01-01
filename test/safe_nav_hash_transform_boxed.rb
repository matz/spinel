# A boxed Hash's block transforms behind `&.`: the answer goes into a box once.
class Token
  attr_reader :keys, :values
  def initialize(header)
    @keys = header&.transform_keys(&:to_s)
    @values = header&.transform_values { |v| [v] }
  end
end
def token(header = {}) = Token.new(header)
[token, token({ "a" => 1 }), token({ kid: "k", 2 => nil }), token(nil)].each do |t|
  p t.keys, t.values
end
def plain(h) = h.transform_keys(&:to_s)
p plain({ a: 1 }), plain({ "b" => "c" })
def sized(h) = h&.transform_keys { |k| k.to_s * 2 }&.size
p sized({ a: 1, b: 2 }), sized({ "x" => 1 }), sized(nil)
def mixed(v) = v&.transform_values(&:to_s)
p mixed({ a: 1 }), mixed({ "a" => nil }), mixed(nil)
begin
  mixed(3)
rescue NoMethodError => e
  puts e.message
end
