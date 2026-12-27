# The same as inline_rbs_array_param_unread_return.rb in a program that calls
# methods by computed names (json's library does), where no walk tells who
# reads a value: a call that ends a method declared `void` hands the converted
# copy to nobody.
class Desk
  def initialize
    @seen = []
  end

  #: (Array[String]) -> void
  def tell(names)
    names.each { |name| @seen << name.upcase }
  end

  #: (Array[untyped], bool) -> void
  def by_length(names, long)
    long ? tell(names.reverse) : tell(names)
  end

  attr_reader :seen
end

mixed = ["a", 1, "bc"].select { |value| value.is_a?(String) }
desk = Desk.new
desk.by_length(mixed, mixed.size > 5)
p desk.public_send(ARGV[0] || "seen"), mixed
