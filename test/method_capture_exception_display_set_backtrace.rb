# spinel: share
# e.method(:display) and e.method(:set_backtrace), taken in a helper that only
# rescued exceptions reach, call the exception's, as is_a?, send and the other
# names every object has do there. A call on a boxed value does the same:
# x.display(*args), with no port or with one, and x.set_backtrace(lines).
class Failure < StandardError
  def initialize(msg = "m")
    super
    @code = 7
  end
end

def shower(e) = e.method(:display)
def marker(e) = e.method(:set_backtrace)
def kind(e, k) = e.method(:is_a?).call(k)
def sent(e, name) = e.method(:send).call(name)
def ivar(e, name) = e.method(:instance_variable_get).call(name)

[RuntimeError, Failure].each do |k|
  begin
    raise k, "m"
  rescue => e
    puts "#{k}:"
    p shower(e).call, shower(e).call($stdout)
    p shower(e).name, shower(e).arity, shower(e) == shower(e), shower(e).receiver.equal?(e)
    p marker(e).call(["app.rb:1", "app.rb:2"]), e.backtrace
    p marker(e).call("app.rb:3"), e.backtrace
    p marker(e).call(nil), e.backtrace
    p marker(e).to_proc.call(["app.rb:4"]), e.backtrace
    p marker(e).name, marker(e).arity, marker(e) == marker(e), marker(e) == shower(e)
    p kind(e, k), kind(e, KeyError), sent(e, :message), ivar(e, :@code)
  end
end

def show(x, *args) = x.display(*args)
def mark(x, lines) = x.set_backtrace(lines)
[1, "two", :three, 4.5, nil, [6, "s"], { a: 7 }, Failure.new].each do |x|
  p show(x), show(x, $stdout)
end
e = [Failure.new, 1][ARGV.size]
p mark(e, ["lib.rb:1"]), e.backtrace, mark(e, nil), e.backtrace
begin
  mark([1, e][ARGV.size], [])
rescue NoMethodError => n
  puts n.message
end
