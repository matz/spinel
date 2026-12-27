# A `return` or a `next` in a lambda that a case calls gives the lambda's answer
def small(v)
  case v
  when ->(x) { return x < 10 } then :small
  when ->(x) { next true if x == 10; raise "past #{x}" } then :ten
  else :other
  end
end
p small(3), small(10)
begin
  small(11)
rescue => e
  p e.message
end

def kind(v)
  case v
  when ->(x) { if x == 1 then return true else return false end } then :one
  when ->(x) { [1, 2].each { |y| return true if x == y }; false } then :two
  when ->(x) { [1, 2].each { |y| next if y == 1 }; x == 3 } then :three
  else :none
  end
end
p kind(1), kind(2), kind(3), kind(4)

k = case Integer when ->(c) { return c == Integer } then :class end
s = case "ab" when 5, ->(t) { return t.size == 2 } then :string end
n = case nil when ->(z) { return z.nil? } then :nil end
p k, s, n

# a `return` in a lambda inside it is that lambda's own
r = case 1
    in ->(v) { lambda { return false }; v > 3 } then :hit
    else :miss
    end
w = case 1 when ->(v) { lambda { return false }.call; v < 3 } then :hit else :miss end
p r, w
