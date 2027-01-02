class String
  def original = [1]
  alias pick original
  alias to_ary pick unless ARGV.empty?
end
p :ok

class Array
  def original = 42
  alias pick original
  alias saved pick if ARGV.empty?
end

class Other
end

p Other.method_defined?(:saved)
