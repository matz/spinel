class A
  def original = 42
  alias pick original
  alias saved pick if ARGV.empty?
end

class Other
end

p Other.new.private_methods.include?(:saved)
p Other.method_defined?(:saved)
