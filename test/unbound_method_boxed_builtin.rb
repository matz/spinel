# bind_call on a boxed UnboundMethod of a program's method on a builtin class
def t
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
class Float; def zf(a) = [self, a]; end
class Integer; def zi(a) = [self, a]; end
class String
  def zs(a) = [self, a]
  def app = self << "x"
end
class Symbol; def zy(a) = [self, a]; end
class Range; def zr(a) = [self, a]; end
class Array; def za(a) = [self, a]; end
class Hash; def zh(a) = [self, a]; end
class NilClass; def zn(a, b) = [a, b]; end

# from a value
t { [1.5.method(:zf).unbind, 1][0].bind_call(1.5, 2) }
t { [1.5.method(:zf).unbind, 1][0].bind_call(1.5) }
t { [7.method(:zi).unbind, 1][0].bind_call(7, 2) }
t { ["ab".method(:zs).unbind, 1][0].bind_call("ab", 2) }
t { ["ab".method(:zs).unbind, 1][0].bind_call(:ab, 2) }
t { [:s.method(:zy).unbind, 1][0].bind_call(:s, 2) }
t { [(1..2).method(:zr).unbind, 1][0].bind_call(1..2, 2) }
t { [[1].method(:za).unbind, 1][0].bind_call([1], 2) }
t { [{ 1 => 2 }.method(:zh).unbind, 1][0].bind_call({ 1 => 2 }, 2, 3) }
# from the class
t { [Float.instance_method(:zf), 1][0].bind_call(1.5, 2) }
t { [Integer.instance_method(:zi), 1][0].bind_call(7, 2) }
t { [Integer.instance_method(:zi), 1][0].bind_call(7, 2, 3) }
t { [String.instance_method(:zs), 1][0].bind_call("ab", 2) }
t { [Float.instance_method(:zf), 1][0].bind_call(Object.new, 2) }
t { [Array.instance_method(:za), 1][0].bind_call(Object.new, 2) }
# the method changes its receiver
s = +"a"
[s.method(:app).unbind, 1][0].bind_call(s)
p s
# a method of nil checks its argument count
t { nil.method(:zn).unbind.bind_call(nil, 1) }
t { nil.method(:zn).unbind.bind_call(nil) }
t { nil.method(:zn).call(1) }
t { nil.method(:zn).call(1, 2) }
