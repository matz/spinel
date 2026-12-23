# Math::DomainError is a StandardError that a program can make, raise and subclass.
p Math::DomainError.superclass, Math::DomainError.name, Math::DomainError.new("q")
begin
  raise Math::DomainError, "x"
rescue ArgumentError
  p :argument_error
rescue StandardError => e
  p e
end
begin
  raise Math::DomainError
rescue => e
  p e, e.message
end
class Sub < Math::DomainError; end
begin
  raise Sub, "s"
rescue Math::DomainError => e
  p e, Sub.superclass
end
begin
  Math.sqrt(-1)
rescue Math::DomainError => e
  p e, e.is_a?(StandardError)
end
p Math::DomainError === (Math.log(-1) rescue $!), Math.const_get(:DomainError)
module Calc
  include Math
  def self.error = DomainError
end
p Calc.error
