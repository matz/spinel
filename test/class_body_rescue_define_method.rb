# In a body with a rescue clause, a define_method of a literal name with a
# block cannot raise, so what follows it still runs before a later raise.
class K
  def x = :old
  define_method(:dm) { 6 }
  alias z x
  private :dm
  attr_reader :v
  raise "q"
  def later = 1
rescue => e
  p e.message
end
p K.new.z, K.new.respond_to?(:dm), K.new.respond_to?(:v)
p K.new.respond_to?(:later)

class M
  def self.x = :olds
  class << self
    define_method(:dm) { 7 }
    alias z x
    raise "r"
  rescue => e
    p e.message
  end
end
p M.z, M.dm
