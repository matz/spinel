# A break in a to_h block is the to_h's value. It left only the walk, and
# to_h was then called on the break's value.
p([1, 2, 3].to_h { |x| break x * 10 if x > 2; [x, x] })
p([1, 2, 3].to_h { |x| break if x > 2; [x, x] })
p([1, 2, 3].to_h { |x| break [x, 9] if x > 2; [x, x] })
p([1, 2, 3].to_h { |x| break [[x, 9]] if x > 2; [x, x] })
p([1, 2, 3].to_h { |x| break x if x > 5; [x, x.to_s] })
p((1..5).to_h { |x| break x * 10 if x > 3; [x, x] })
p({a: 1, b: 2}.to_h { |k, v| break k if v > 1; [k, v] })
p({a: 1, b: 2}.to_h { |k| break k if k == :b; [k, k] })
p({"a" => 1.5}.to_h { |k, v| break v if k == "b"; [v, k] })
p(%w[a b].each_with_index.to_h { |s, i| break s if i > 0; [s, i] })
p(%w[a b].each_with_index.to_h { |s, i| break s if i > 1; [s, i] })
p([1, 2].each.to_h { |x| break x if x > 1; [x, x] })
p([[1, 2], [3, 4]].to_h { |a, b| break a + b if a > 1; [b, a] })
p(ENV.to_h { |k, v| break 5; [k, v] })

sum = 0
p([1, 2, 3].to_h { |x| sum += x; break sum if x > 1; [x, sum] })
p sum

# a break of a block or a loop inside is its own
p([1, 2].to_h { |x| y = [5, 6].each { |z| break z }; [x, y] })
p([1, 2].to_h { |x| while true do break end; [x, x] })
p([1, 2].to_h { |x| break [7].to_h { |z| break z } if x > 1; [x, x] })

def pick(a, n)
  h = a.to_h do |x|
    break "over" if x > n
    return "at #{x}" if x == n
    next [x, nil] if x == 0
    [x, x * 2]
  end
  h
end
p pick([0, 1, 2], 3)
p pick([0, 1, 4], 3)
p pick([0, 1, 3], 3)

class List < Array; end
p(List.new([1, 2]).to_h { |x| break x if x > 1; [x, x] })

# the block may change the Array it walks
a = [1, 2]
p(a.to_h { |x| a[1] = 3 if x == 1; break 0 if x == 99; [x, x] })
b = [1, 2, 3]
p(b.to_h { |x| b.pop if x == 1; break 0 if x == 99; [x, x] })
c = [1]
p(c.to_h { |x| c << x + 1 if x < 4; break c.size if x == 4; [x, x] })
d = ["a", :b]
p(d.to_h { |x| d << 1.5 if x == "a"; break 0 if x == 99; [x, x] })

def __enum_boxed(x) = x + 1
p __enum_boxed(1)

def try
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
try { [1, 2].to_h { |x| break x if x > 1; x } }
try { [1, 2].to_h { |x| break x if x > 1; [x] } }
try { (1..2).to_h { |x| break x if x > 1; x } }
try { {a: 1}.to_h { |k, v| break k if v > 1; v } }
