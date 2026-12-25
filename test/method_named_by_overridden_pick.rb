# a method's name picked by an Array method the program replaces with define_method, alias or send
class Array
  def mine = :actual
  define_method(:first) { :actual }
  alias last mine
end
class Hash
  send(:define_method, :fetch) { |k| :actual }
end
class Reader
  def literal = 1
  def actual = 2
end
r = Reader.new
p r.method([:literal].first).call
p r.method([:literal].last).call
p r.method({ a: :literal }.fetch(:a)).call
