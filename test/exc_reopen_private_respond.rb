# respond_to? on a rescued exception asks the visibility of the reopened
# builtin exception's method that the object's class reaches first
class IndexError
  private def of_parent = 1
  private def shown_below = 1
end
class KeyError
  private def inner = 1
  def later = 1
  private :later
  protected def guarded = 1
  def open = 1
  def shown_below = 2
end
class Below < KeyError
  def inner = 2
  private def open = 2
end

def pick(n) = n > 0 ? RuntimeError : KeyError
def pick_below(n) = n > 0 ? RuntimeError : Below

[pick(0), pick_below(0)].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.respond_to?(:of_parent), e.respond_to?(:of_parent, true)
    p e.respond_to?(:inner), e.respond_to?(:inner, true)
    p e.respond_to?(:later), e.respond_to?(:later, true)
    p e.respond_to?(:guarded), e.respond_to?(:guarded, true)
    p e.respond_to?(:open), e.respond_to?(:open, true)
    p e.respond_to?(:shown_below), e.respond_to?(:shown_below, true)
  end
end

# a `private` written by a later body does not reach a query that ran before it
class KeyError; def detail = 1; end
begin
  raise pick(0), "x"
rescue => e
  p e.respond_to?(:detail)
  class KeyError; private :detail; end
end

# nor does a private `key` in the parent class hide KeyError's own `key`
class IndexError; private def key = 1; end
begin
  raise pick(0).new("x", receiver: {}, key: :k)
rescue => e
  p e.respond_to?(:key)
end

# and the same query, on a class of the program's below the reopening
class KeyError; def extra = 1; end
class Under < KeyError; end
def under(n) = n > 0 ? RuntimeError : Under
begin
  raise under(0), "x"
rescue => e
  p e.respond_to?(:extra)
  class KeyError; private :extra; end
end

# a list of names, and an alias of a private method
class StandardError
  def in_list(*) = :r
  private [:in_list]
  def source = 1
  private :source
  alias copied source
end
begin
  raise "x"
rescue => e
  p e.respond_to?(:in_list, nil), e.respond_to?(:copied, nil)
  p e.respond_to?(:in_list), e.respond_to?(:copied)
  p e.respond_to?(:copied, true)
end
