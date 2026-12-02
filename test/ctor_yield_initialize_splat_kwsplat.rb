# `new(*args, **kw)` into an initialize that yields binds the keywords
# from the `**` hash, not their zero value.
class Chat
  def initialize(first, token:) = @answer = [first, token, block_given? ? yield : :none]
  def answer = @answer
end

p Chat.new(*[:first], **{token: :kept}).answer
p Chat.new(*[:first], **{token: false}).answer
p Chat.new(*[:first], **{token: :kept}) { :blk }.answer

a = [:first]
h = {token: :kept}
p Chat.new(*a, **h).answer
p Chat.new(*a, **h) { 2 }.answer

def fwd(*, **, &) = Chat.new(*, **, &)
p fwd(:a, token: :b).answer
p fwd(:a, token: :b) { 1 }.answer

class Opt
  def initialize(x, y = 2, k: 10, **rest)
    @v = [x, y, k, rest, block_given? ? yield : nil]
  end
  attr_reader :v
end

p Opt.new(*[1], **{k: 3}).v
p Opt.new(*[1, 5], **{z: 4}).v
p Opt.new(*[1], k: 7, **{q: 8}) { :b }.v
p Opt.new(*[1], **{}).v

begin
  Chat.new(*a, **{})
rescue ArgumentError => e
  p e.message
end
begin
  Chat.new(*a, **{token: 1, extra: 2})
rescue ArgumentError => e
  p e.message
end
begin
  Chat.new(:x, **{token: 1, extra: 2})
rescue ArgumentError => e
  p e.message
end
