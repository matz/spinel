# A `<=>` answer that is no number, in a program that reopens operators the
# answer's own `> 0` does not run: each still raises the builtin's error.
# String#< is never asked (its `>` raises first), FalseClass#> is false's
# alone, and
# Comparable in Array gives true no `>`.
class Array
  include Comparable
end
class String
  def <(o) = true
end
class FalseClass
  def >(o) = true
end
class R
  include Comparable
  def initialize(r) = @r = r
  def <=>(o) = @r
end
class StrCmp
  def <=>(o) = "x"
end
class SymCmp
  def <=>(o) = :s
end
class TrueCmp
  def <=>(o) = true
end
[0, "x", :s, true].each do |r|
  begin
    p [R.new(r), R.new(r)].sort.size
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
  begin
    p R.new(r) == R.new(r)
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end
[[StrCmp.new, StrCmp.new], [SymCmp.new, SymCmp.new], [TrueCmp.new, TrueCmp.new]].each do |pair|
  begin
    p pair.sort.size
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end
