# A delegated `any?` with a block, in a program where every method the send may
# name answers true or false: the call is typed a Boolean, and its arm for no
# argument and a block was left out (ArgumentError, "given 0, expected 0..1").
require "delegate"
require "pathname"
class TokenList < SimpleDelegator
end
def never(name) = gem(name)
class Config
  def run(tool) = send(tool.to_s)
end
t = ARGV.size > 5 ? nil : TokenList.new([3, 4, 5])
p t.any? { |x| x > 4 }
p t.none? { |x| x > 4 }, t.all?(Integer), t.any?
