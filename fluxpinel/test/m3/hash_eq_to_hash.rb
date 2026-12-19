# Hash#== and Hash#eql? with an object that has to_hash
class Row
  def to_hash = {"a" => 1}
  def ==(o) = (puts "Row#== called"; o == to_hash ? 1 : nil)
  def eql?(o) = (puts "Row#eql? called"; 5)
end

p({"a" => 1} == Row.new)
p({"a" => 2} == Row.new)
p({"a" => 1}.eql?(Row.new))

class Plain
  def ==(o) = (puts "Plain#== called"; true)
  def eql?(o) = (puts "Plain#eql? called"; true)
end

p({"a" => 1} == Plain.new)
p({"a" => 1}.eql?(Plain.new))
p({"a" => 1} == 1)
p({"a" => 1} == nil)

class NilHash
  def to_hash = nil
  def ==(o) = true
end

p({} == NilHash.new)

class Ary
  def to_ary = [1]
  def ==(o) = (puts "Ary#== called"; o == to_ary ? 1 : nil)
end

p([1] == Ary.new)
p([2] == Ary.new)
p([1].eql?(Ary.new))

class Priv
  def ==(o) = true
  private def to_hash = {}
end
p({"a" => 1} == Priv.new, {"a" => 1} != Priv.new)

class Cmp
  def to_hash = {"a" => 1}
  def ==(o) = o == to_hash
end
h = {"a" => 1}
p h == Cmp.new, h != Cmp.new, h != 1, h != {"a" => 2}

class Missing
  def respond_to_missing?(n, all = false)
    puts "Missing asked about to_hash" if n == :to_hash
    n == :to_hash
  end
  def method_missing(n, *a) = n == :to_hash ? {"a" => 1} : super
  def ==(o) = true
end
p h == Missing.new, h != Missing.new

class EqualHash < Hash
  def ==(other) = (puts "EqualHash#== called"; :equal)
end

class UnequalHashOperand
  def to_hash = {}
  def ==(other) = (puts "UnequalHashOperand#== called"; false)
end

p EqualHash.new != UnequalHashOperand.new
