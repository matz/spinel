# A block that takes an Array apart has the values it took, also when a
# default value clears the Array and the collector runs.
def churn = (GC.start; 60.times { |i| "z#{i}" * 9 }; 1)
def check(name, made)
  bad = 0
  200.times do |i|
    want = ["p#{i}" * 9, "q#{i}" * 9]
    bad += 1 unless made.call(want.map(&:dup)) == want
  end
  p [name, bad]
end
check(:post, ->(arr) { proc { |a, b = (arr.clear; churn), *r, c| [a, c] }.call(arr) })
check(:optional, ->(arr) { proc { |a, b, c = (arr.clear; churn)| [a, b] }.call(arr) })
check(:pattern, ->(arr) { proc { |a, b = (arr.clear; churn), (c, d)| [a, c] }.call(arr) })
check(:each, ->(arr) { [arr].each { |a, b = (arr.clear; churn), *r, c| return [a, c] } })
check(:yield, ->(arr) { def once(x) = yield(x); once(arr) { |a, b = (arr.clear; churn), *r, c| [a, c] } })
