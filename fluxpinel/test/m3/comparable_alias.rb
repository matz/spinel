# an alias of an operator of Comparable
class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = other.is_a?(Ver) ? n <=> other.n : nil
  alias_method :before?, :<
  alias_method :after?, :>
  alias at_most? <=
  alias at_least? >=
  alias same? ==
end
class Sub < Ver
  def before?(other) = [:sub, super]
end
a, b = Ver.new(1), Ver.new(2)
p a.before?(b), a.after?(b), a.at_most?(a), b.at_least?(a), a.same?(Ver.new(1)), a.same?(b)
p Sub.new(1).before?(b), a.send(:before?, b), a.public_send(:after?, b), a.method(:before?).call(b), [a, b].map { |v| v.after?(a) }
begin
  a.before?(3)
rescue ArgumentError => e
  p e.message.sub(/#<Ver.*?>|Ver/, "Ver")
end
class Plain
  def <=>(other) = 0
end
begin
  Plain.new < Plain.new
rescue NoMethodError => e
  p e.name
end
# an == of the program on top of the one it had
class Ver
  alias plain_eq ==
  def ==(other) = other == :any || plain_eq(other)
end
p a == :any, a == Ver.new(1), a == b, a != b, a.equal?(Ver.new(1)), a.eql?(Ver.new(1))
class Id
  include Comparable
  alias old_eq ==
  def ==(other) = old_eq(other)
end
i = Id.new
p i == i, i == Id.new
p BasicObject.instance_method(:==).bind_call(b, Ver.new(2))
