# The hidden method a Struct's super with a block calls is not replaced by an
# alias of the same name.
class Alias0 < Struct.new(:a)
  def other = yield(:wrong)
  def each = super { |x| yield x }
  alias_method :"__struct each", :other
end
Alias0.new(3).each { |x| p x }
Alias0.new(3).send(:"__struct each") { |x| p x }
