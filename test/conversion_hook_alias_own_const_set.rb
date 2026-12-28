# The program's own const_set sets no constant: `const_set(:R, Range)` stays a call to it, so `class M::R` opens
# a class of the program, Range#to_a stays the builtin and the splat runs.
module M
  def self.const_set(n, v) = nil
  const_set(:R, Range)
end
class M::R; def to_a = [:own]; end
p [*(1..3)]
p M::R.new.to_a
