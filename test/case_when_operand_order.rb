# `when v` is `v === subject`, and so is `in ^v`: where the subject may be of
# several types, the arm's value is still the receiver of the comparison.
class Less
  attr_reader :n
  def initialize(n); @n = n; end
  def ==(o) = o.is_a?(Less) && n < o.n
end

# equal to everything, when it is the one asked
class Any
  def ==(o) = true
end

ARR = [Less.new(2)]
HSH = { a: Less.new(2) }
SYM = :s

def when_array(x) = case x when ARR then :hit else :miss end
def when_hash(x) = case x when HSH then :hit else :miss end
def when_literal(x) = case x when [Less.new(2)] then :hit else :miss end
def pin_array(x) = case x; in ^(ARR) then :hit else :miss end
def pin_hash(x) = case x; in ^(HSH) then :hit else :miss end
def pin_local(x, y = [Less.new(2)]) = case x; in ^y then :hit else :miss end
def pin_test(x) = (x in ^(ARR))

def stmt_array(x)
  case x
  when ARR then puts "hit"
  else puts "miss"
  end
  nil
end

def stmt_hash(x)
  case x
  when HSH then puts "hit"
  else puts "miss"
  end
  nil
end

[[Less.new(1)], [Less.new(3)], { a: Less.new(1) }, { a: Less.new(3) }, 5, nil].each do |x|
  p [when_array(x), when_hash(x), when_literal(x)]
  p [pin_array(x), pin_hash(x), pin_local(x), pin_test(x)]
  stmt_array(x)
  stmt_hash(x)
end

# a subject known to be an Array
def typed_pin(x) = case x; in ^(ARR) then :hit else :miss end
p [typed_pin([Less.new(1)]), typed_pin([Less.new(3)])]

# nil, true, a Symbol and an Array never ask the subject's own ==
def when_builtin(x)
  case x
  when nil then :nil
  when true then :true
  when :t then :symbol
  when SYM then :constant
  when [1, 2] then :array
  else :none
  end
end

def pin_builtin(x, s = :s, a = [1, 2])
  case x
  in ^s then :symbol
  in ^a then :array
  else :none
  end
end

[Any.new, nil, true, :t, :s, [1, 2], 7, "s"].each { |x| p [when_builtin(x), pin_builtin(x)] }
