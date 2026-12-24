class B; def r(*a) = [:b, a]; end
module M; def r(a, b) = [:m, a, b]; end
class Ran < B; include M if ARGV.size < 3; end
class Skipped < B; include M if ARGV.size > 3; end
[Ran.new, Skipped.new].each do |o|
  p o.r(1, 2)
  p o.method(:r).parameters
end
