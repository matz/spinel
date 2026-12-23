# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method of IO that a `super` in File reaches is still refused: builtin classes have no parent link.
module M
  def m = :m
end
class C
  def hi(x) = :hi
end
class Call
  def initialize(m) = @m = m
  def make
    lambda do |target, value|
      target.send(@m, target)
    end
  end
end
p Call.new([:h, :i].join.to_sym).make.call(C.new, 1)
class IO
  def helper(base) = (base.extend M; :done)
end
class File
  def helper(base) = super
end
File.open('/dev/null') { |f| p((f.helper(C.new) rescue :rescued)) }
