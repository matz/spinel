# defined? of break, next, redo, retry and return is "expression"; the jump
# is not taken. It was nil.
while true
  p defined?(break), defined?(next), defined?(redo)
  break
end
def m = defined?(return)
p m
def y = defined?(yield)
p y, y { }
p defined?(break 1), defined?(return 2) if false
def r2 = [defined?(return 2), defined?((return))]
p r2
[1].each { p defined?(next), defined?(break), defined?(next 5) }
begin
  raise "x"
rescue
  p defined?(retry)
end
p defined?(begin; 1; end), defined?((1; 2)), defined?(if true then 1 end), defined?(while false; end), defined?(case 1 when 1 then 2 end), defined?(-> { 1 }), defined?([1]), defined?({a: 1}), defined?(1..2), defined?("a#{1}"), defined?(:a), defined?(/x/), defined?(!1), defined?(not(1)), defined?(1 && 2), defined?(1 || 2)
