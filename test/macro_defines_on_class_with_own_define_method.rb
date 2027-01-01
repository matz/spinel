# A class method that calls another class's define_method: the class's own is called as it stands.
class Own
  def self.define_method(n) = puts("own #{n}")
end
class Caller
  def self.reg(n)
    Own.define_method(n) { 1 }
  end
  reg :a
end
p Own.new.respond_to?(:a)
