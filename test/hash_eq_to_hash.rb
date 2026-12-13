class Row
  def to_hash = {"a" => 1}
  def ==(o) = (puts "Row#== called"; o == to_hash ? 1 : nil)
  def eql?(o) = (puts "Row#eql? called"; 5)
end

p({"a" => 1} == Row.new)
p({"a" => 2} == Row.new)
p({"a" => 1}.eql?(Row.new))
p({"a" => 1} != Row.new)

class Plain
  def ==(o) = (puts "Plain#== called"; true)
  def eql?(o) = (puts "Plain#eql? called"; true)
end

p({"a" => 1} == Plain.new)
p({"a" => 1}.eql?(Plain.new))
p({"a" => 1} == 1)

mixed = [{"a" => 1}, Row.new, Plain.new, 1]
mixed.each do |x|
  mixed.each do |y|
    puts "#{x.class} #{y.class}: #{x == y} #{x.eql?(y)}" if x.is_a?(Hash)
  end
end

class Priv
  def ==(o) = true
  def eql?(o) = true
  private def to_hash = {}
end
p({"a" => 1} == Priv.new)
p({"a" => 1}.eql?(Priv.new))
p [{"a" => 1}].include?(Priv.new)

class Cmp
  def to_hash = {"a" => 1}
  def ==(o) = o == to_hash
end
class CmpSub < Cmp; end
cr = Cmp.new
p cr == {"a" => 1}
h = {"a" => 1}
p({"a" => 1} == Cmp.new)
p h == Cmp.new
p [h] == [Cmp.new]
p [h].include?(Cmp.new)
p h == CmpSub.new

class NoEqlRow
  def to_hash = {"a" => 1}
  def ==(o) = o == to_hash
end
class NoEqlRow2
  def to_hash = {"b" => 1}
  def ==(o) = true
end
p h.eql?(NoEqlRow.new)
p({"a" => 1}.eql?(NoEqlRow2.new), [{"a" => 1}].eql?([NoEqlRow2.new]))
