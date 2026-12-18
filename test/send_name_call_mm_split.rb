# A dynamic send whose name is a call that a method_missing split holds the
# receiver of: the send's argument takes the split, whose held local the
# method_missing arm's to_sym then reads
class Prox
  def method_missing(name, *args) = :"mm_#{name}"
  def respond_to_missing?(*) = true
end
class Machine
  def attribute_name = :status
end
class Rec
  def self.machine(k) = (k == :p ? Prox.new : Machine.new)
  def status = "draft"
  def mm_attribute_name = "via mm"
  def read(k) = send(self.class.machine(k).attribute_name)
end
p Rec.new.read(:m)
p Rec.new.read(:p)
