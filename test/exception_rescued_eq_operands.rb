# spinel: share
# A method that a rescued exception's own class gives it runs on that exception
# and on the argument written, also where the argument makes an object or runs a
# method of its own.

class Err < StandardError
  def ==(o)
    puts "#{message} == #{o.class} #{o.message}, itself: #{equal?(o)}"
    message == o.message
  end
  def with(o, *rest) = [message, o.message, rest]
end
class Other < StandardError
  def ==(o) = raise("not asked")
  def with(o, *rest) = [:other, o.message]
end

def boom(k = Err, text = "raised")
  raise k, text
rescue StandardError => e
  e
end
def fresh(text)
  puts "made #{text}"
  Err.new(text)
end

x = boom
p x == Err.new("new")
p x == fresh("raised")
p Err.new("new") == x
k = [Err, 1][0]
p x == k.new("raised"), k.new("other") == x
p x == [Err.new("listed"), 1][0]
p x == x
p x != Err.new("raised"), x != k.new("new")
p x == (x = boom(Err, "second")), x.message
p boom(Err, "one") == boom(Err, "two")
p x&.==(k.new("safe")), (nil if x == k.new("second"))

p x.with(Err.new("arg")), x.with(k.new("arg"), [fresh("in")].size, "r" * 2), x&.with(fresh("safe"), 1)
def ask(e, o) = e == o
def ask_new(e, t) = e == Err.new(t)
def ask_each(e, ts) = ts.map { |t| e == Err.new(t) }
p ask(x, Err.new("second")), ask_new(x, "second"), ask_each(x, %w[second third])
c = boom(Err, "cause").cause
p c&.==(Err.new("none")), c.nil?
