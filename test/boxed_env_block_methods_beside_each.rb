# The block methods of ENV held beside a Hash and an object of the program that
# has an each of its own (see boxed_env_block_methods.rb).
ENV.replace("A" => "1", "B" => "2")

class Rows
  include Enumerable
  def each
    yield 1
    :rows
  end
  def each_pair = yield(3, 4)
end
[ENV, { "A" => "1", "B" => "2" }, Rows.new].each do |x|
  x.each { |k, v| p [k, v] }
  p x.each { |k, v| }.equal?(x)
  p x.each { |k, v| break 5 }
  x.each_pair { |k, v| p [k, v] }
  p x.any? { |k, v| v == "2" }
  p x.map { |k, v| k }
  p x.each_with_index { |k, v| }.equal?(x)
  p x.each_slice(1) { |k| }.equal?(x)
  y = x.each { |k, v| }
  p y.equal?(x)
end
