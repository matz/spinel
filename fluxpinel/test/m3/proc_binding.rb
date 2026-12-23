# Proc#binding: the scope where the block was written.
def make
  secret = 7
  [-> { secret }, proc { |x| inner = x; secret += inner }]
end
read, add = make
b = read.binding
p b.class, b.local_variable_get(:secret), b.eval("secret * 2"), eval("secret", read.binding)
add.call(3)
p b.local_variable_get(:secret), b.local_variable_defined?(:inner), b.local_variables
b.local_variable_set(:secret, 1)
p read.call, b.receiver
class Holder
  def initialize = @v = 5
  def block = proc { @v }
  def given(&block) = block.binding
end
p Holder.new.block.binding.eval("@v"), Holder.new.block.binding.receiver.class
here = "outer"
p Holder.new.given { }.local_variable_get(:here), Holder.new.given { }.receiver
p b.source_location == read.source_location, proc { }.binding.source_location.last
begin
  :upcase.to_proc.binding
rescue ArgumentError => e
  p e.message
end
p proc { }.dup.binding.local_variable_get(:here)
def check(block, code) = eval(code, block.binding)
count = 4
p check(-> { }, "count + 1")
