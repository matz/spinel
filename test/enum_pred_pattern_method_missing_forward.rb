# A method_missing that forwards its block to a Hash's none?(pattern) tests
# the pattern; no block was given, so running the block raised LocalJumpError.
class Tally
  def self.none? = true
end

class Slot
  def initialize(i) = @i = i
  def method_missing(symbol, *args, &block) = @i.public_send(symbol, *args, &block)
  def respond_to_missing?(symbol, include_all = false) = @i.respond_to?(symbol, include_all)
end

s = Slot.new([{ a: 1 }, Tally][ARGV.size])
p s.none? { |k, val| val == 2 }
p s.none?(Array)
p s.none?(Integer)
