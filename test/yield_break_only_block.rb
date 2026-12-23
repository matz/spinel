# A block whose value is a break leaves the call, so the yield it feeds has
# no value of its own. A consumer that expects a String, Float or Array
# beside it compiles as it does for an Integer.
def int_sum; acc = 0; acc += yield(1); acc; end
def float_sum; acc = 0.0; acc += yield(1); acc; end
def str_sum; acc = ""; acc += yield(1); acc; end
def str_push; acc = +""; acc << yield(1); acc; end
def ary_sum; acc = []; acc += yield(1); acc; end
def ary_concat; acc = []; acc.concat(yield(1)); acc; end
def times_sum; acc = 0; 3.times { |i| acc += yield(i) }; acc; end
def str_times; acc = ""; 3.times { |i| acc += yield(i) }; acc; end
def plus_one; yield(1) + 1; end
def hash_store; h = {}; h[:k] = yield(1); h; end

class Acc
  def initialize; @s = ""; @n = 0; end
  def add_s; @s += yield(1); @s; end
  def add_n; @n += yield(1); @n; end
end

p int_sum { |x| break 7 }
p float_sum { |x| break 7.5 }
p str_sum { |x| break "s" }
p str_push { |x| break "p" }
p ary_sum { |x| break [1] }
p ary_concat { |x| break [2] }
p times_sum { |x| break 9 if x == 1; 2 }
p str_times { |x| break "t" if x == 1; "u" }
p plus_one { |x| break 40 }
p hash_store { |x| break :v }
p Acc.new.add_s { |x| break "a" }
p Acc.new.add_n { |x| break 5 }
p([1, 2].each.sum { |x| break 7 })
p([1, 2].each.sum(1) { |x| break 7 })

def str_plus = "a" + yield(1)
def starts = "ab".start_with?(yield(1))
# under an ensure or a rescue the break is a throw
def str_ensure; acc = ""; acc += yield(1); acc; ensure; puts "ensure"; end
def str_rescue
  acc = ""
  begin
    acc += yield(1)
  rescue ArgumentError
    acc = "r"
  end
  acc
end

p str_plus { |x| break "plus" }
p starts { |x| break "st" }
p str_ensure { |x| break "en" }
p str_rescue { |x| break "re" }
