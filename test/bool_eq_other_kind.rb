# true and false equal no value of another kind: an Array, a Hash (an
# empty `{}` or `[]` included), a Time or a Proc is never ==, and != is
# its opposite. The argument still runs.
p(false == {})
p(true == [1])
p(true == [])
p(false != {})
p(true != [1])
a = [1, 2]
p(false == a)
p(true == ["a"])
p(true == Time.at(0))
p(true == proc { 1 })
def arg
  puts "arg"
  [3]
end
p(true == arg)
p(false != arg)
