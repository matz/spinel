# (1..).zip(a) { } with a block that breaks reads the Range as far as the
# break, whatever else the program defines: a method with a rest parameter,
# or one that yields through another, made it list the Range first
def counted(first, second = 0, *more)
  raise ArgumentError, "given #{more.length}" unless more.empty?
  [first, second]
end

def twice(*values)
  once(values) { |v| yield v }
end
def once(values) = yield(values)

p((1..).zip([1, 2]) { |x| break x if x[0] > 2 })
p((1..nil).zip([1]) { |a, b| break [a, b] if a > 1 })
open = (5..)
p(open.zip([7]) { |x| break x })
p((1..).each_slice(2) { |a| break a if a[0] > 3 })
p((1..).inject(10) { |a, x| break a if x > 3; a + x })
p((1..).map { |x| break x if x > 3 })

begin
  (..3).zip([1]) { |x| p x }
rescue TypeError => e
  puts e.message
end
p((1..2).zip([3]) { |x| p x })

p counted(1), counted(1, 2)
begin
  counted(1, 2, 3)
rescue ArgumentError => e
  puts e.message
end
p twice(1, 2) { |v| v }
