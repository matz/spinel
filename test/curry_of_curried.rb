# A curried proc is a Proc, so it has curry too: without a count it takes the
# arguments that are left, with one it collects that many first. The program
# was refused.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue ArgumentError => e
  puts "#{name}: #{e.message}"
end
add = ->(a, b, c) { a + b + c }
loose = proc { |a, b, c| (a || 0) + (b || 0) + (c || 0) }
try("twice") { add.curry.curry[1][2][3] }
try("partial") { add.curry[1].curry[2][3] }
try("partial of two") { add.curry[1, 2].curry[3] }
try("partial, both at once") { add.curry[1].curry[2, 3] }
try("three times") { add.curry[1].curry[2].curry[3] }
try("too many") { add.curry[1, 2].curry[3, 4] }
try("nil") { add.curry[1].curry(nil)[2][3] }
try("proc") { loose.curry[1, 2].curry[3, 4, 5] }
try("strings") { ->(a, b) { a + b }.curry["a"].curry["b"] }
try("in a variable") { one = add.curry.call(1); two = one.curry.call(2); [two.curry.call(3), one.curry.call(2, 3)] }
try("arity and lambda?") { [add.curry[1].curry.arity, add.curry[1].curry.lambda?, loose.curry.curry.lambda?] }
try("the first is not changed") { one = add.curry[1]; one.curry[5]; one[2][3] }

# with a count
try("count") { add.curry(3)[1, 2].curry(1)[3] }
try("count, collected") { add.curry[1].curry(2)[2][3] }
try("count, a rest") { ->(*a) { a.sum }.curry(3)[1].curry(2)[2][3] }
try("count, more than is left") { loose.curry(3)[1, 2].curry(3)[3, 4, 5, 6] }
try("count, too many") { add.curry(3)[1, 2].curry(3)[3, 4, 5, 6] }
try("count in a variable") { n = 2; add.curry[1].curry(n)[2][3] }

# in a parameter and out of an Array
def again(f) = f.curry
def again_by(f, n) = f.curry(n)
try("parameter") { again(add.curry[1])[2][3] }
try("parameter, a lambda too") { [again(add)[1][2][3], again(add.curry)[1][2][3]] }
try("parameter with a count") { again_by(add.curry[1], 2)[2][3] }
try("element") { fs = [add.curry[1], loose.curry[1], 1]; [fs[0].curry[2][3], fs[1].curry[2][3], fs[0].curry(2)[2][3]] }

# each is a new Proc
try("another Proc") { one = add.curry[1]; n = {none: nil, count: 2}[:none]; [one.curry, one.curry(nil), one.curry(n), again(one)].map { |f| [f.equal?(one), f[2][3]] } }
