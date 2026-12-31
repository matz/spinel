require_relative "argcheck"
[[2, 2, 2], [1, 1, 3], [3, 1, 3], [5, 1, -1], [0, 1, -1], [1, 2, 2], [4, 1, 3]].each do |n, min, max|
  begin
    p ArgCheck.arity(n, min, max)
  rescue ArgumentError => e
    p e.message
  end
end
p ArgCheck.require_block { |x| x * 2 }
begin
  ArgCheck.require_block
rescue LocalJumpError => e
  p e.message
end
