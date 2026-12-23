# A def in parentheses under a modifier condition, between the aliases of
# a chain that wraps a method twice: each alias keeps the method it named
# when it ran, whether or not the def runs.
class G
  def hi = "hi"
  def one = old1 + "1"
  def two = old2 + "2"
  alias_method :old1, :hi
  alias_method :hi, :one
  alias_method :old2, :hi
  (def one = "x") if ARGV.size > 99
  alias_method :hi, :two
end
p G.new.hi
p G.new.one

class H
  def hi = "hi"
  def one = old1 + "1"
  def two = old2 + "2"
  alias_method :old1, :hi
  alias_method :hi, :one
  alias_method :old2, :hi
  (def one = "y") unless ARGV.size > 99
  alias_method :hi, :two
end
p H.new.hi
p H.new.one
