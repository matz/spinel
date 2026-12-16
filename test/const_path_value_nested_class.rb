# `k::Inner` through a Class value whose classes hold Inner as a nested
# class in one and as a value constant in another reads each one's own

class A
  class Inner
    def hi = "A::Inner"
  end
end
class B
  Inner = 5
end
class Sub < A; end
class C; end

k = [A, B][ARGV.size]
p k::Inner
p k::Inner.new.hi
m = [B, A][ARGV.size]
p m::Inner
s = [Sub, B][ARGV.size]
p s::Inner
begin
  p [C, A][ARGV.size]::Inner
rescue NameError => e
  p e.message
end
