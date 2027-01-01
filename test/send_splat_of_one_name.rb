# send's splat may be the name alone, where it is no list: a Symbol's own [0] is
# its first letter, which the send took for the name.
def go(x, s) = x.public_send(*s)
p go(5, [:+, 3]), go("20", :to_i)
def kw(x, s, **k) = x.public_send(*s, **k)
p kw(2.5, [:round], half: :even), kw(2.5, :round, half: :up), kw(7, :to_s)
def blk(x, s, &b) = x.public_send(*s, &b)
p blk([1, 2], :map) { |v| v + 1 }
p blk([1, 2], [:inject, 10]) { |a, b| a * b }
class Cmd
  def initialize(s) = @s = s
  def on(x) = x.__send__(*@s)
end
p Cmd.new(:size).on("abc"), Cmd.new([:center, 5, "*"]).on("abc")
class User
  def hi(a = 1, *r) = [:hi, a, r]
  private def secret = 1
end
p go(User.new, :hi), go(User.new, [:hi, 2, 3])
[[:secret], :secret, :nope, 3].each do |s|
  p go(User.new, s)
rescue NoMethodError, TypeError, ArgumentError => e
  puts "#{e.class} #{e.message}"
end
def rest(x, *s) = x.public_send(*s)
p rest(4, :*, 5), rest("q", :upcase)
steps = [:to_i, [:+, 3]]
p steps.reduce("20") { |acc, s| acc.public_send(*s) }
