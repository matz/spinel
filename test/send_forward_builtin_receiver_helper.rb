# A method_missing that forwards every name it is handed to a Hash or an
# Array it holds, by send and by public_send: each name reaches the
# builtin's method with its arguments and its block, a name the builtin
# lacks raises NoMethodError, and public_send refuses a private method.
class Bag
  def method_missing(meth, *args, &block) = store.send(meth, *args, &block)
  def respond_to_missing?(m, p = false) = store.respond_to?(m, p)

  private

  def store = (@store ||= {a: 1, b: 3})
end

class List
  def initialize(*xs) = @xs = xs
  def method_missing(meth, *args, &block) = @xs.public_send(meth, *args, &block)
  def respond_to_missing?(m, p = false) = @xs.respond_to?(m, p)
end

o = Bag.new
p o.size
p o.fetch(:a)
p o.max_by { |k, v| v }
p o.public_send(("ke" + "ys").to_sym)
p o.transform_values { |v| v * 2 }
p((o.fetch(:zz) rescue $!.class))
p((o.nope rescue $!.message))
o.each { |k, v| print k, v }
puts
p o.key?(:b)
p o.dig(:a)

l = List.new(3, 1, 2)
p l.sort
p l.map { |x| x * 10 }
p l.first(2)
p l.sum
p l.each_slice(2).to_a
p((l.puts("x") rescue $!.class))
p((l.zork rescue $!.class))
name = "min" + "max"
p l.send(name.to_sym)
