# An Enumerator's include? or member? evaluates its receiver before the
# sought value, as CRuby does.
$n = 1
def src
  $n = 9
  1..5
end
p src.each.include?($n)
$n = 1
p src.each.member?($n)
$n = 1
def arr
  $n = 3
  [1, 2, 3].each
end
p arr.include?($n)
$pr = proc { :none }
def found
  $pr = proc { :changed }
  [1, 2].each
end
p found.find($pr) { |x| x > 5 }
