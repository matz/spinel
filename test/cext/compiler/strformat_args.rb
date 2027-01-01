require_relative "strformat_args"
# an argument that a directive converts by a method of its own (no other call here converts one)
class Amount
  def to_f = 1.5
  def to_i = 7
  def to_s = "amount"
  def inspect = "#<amount>"
end
class Whole
  def to_int = 9
end
class Text
  def to_str = "12"
end
class Bare; end
p FormatValues.render("%.2f %g %d %x %s %p", *[Amount.new] * 6)
p FormatValues.render("%d %o %b %c", Whole.new, Whole.new, Whole.new, 65)
p FormatValues.render("%d %s", Text.new, "t")
["%f", "%d", "%c"].each do |f|
  p FormatValues.render(f, Bare.new)
rescue TypeError => e
  p e.message
end
