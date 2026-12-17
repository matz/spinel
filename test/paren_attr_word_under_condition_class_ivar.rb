# A parenthesized attribute word under a run-time condition in a class body
# that also sets a class-level instance variable a class method reads.
class N
  (attr_reader :foo) if ARGV.size > 99
  @tok = 1
  def self.tok = @tok
end
p N.tok
class M
  ARGV.size > 99 && (attr_accessor :bar)
  ARGV.size > 99 and (attr_writer :baz)
  @tok = 2
  class << self
    attr_reader :tok
  end
end
p M.tok
class K
  (attr_reader :qux) if ARGV.size < 99
  @tok = 3
  def self.tok = @tok
  def initialize = @qux = 4
end
p K.tok, K.new.qux
