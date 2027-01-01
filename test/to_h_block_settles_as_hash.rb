# to_h with a block on a Hash whose class is known late: a method_missing
# anywhere in the program may answer what an instance variable is made of, so
# it is boxed until the types settle. NoMethodError for an internal name, or
# NotImplementedError in a method itself named to_h.
class Ghost
  def method_missing(name, *args) = nil
  def respond_to_missing?(name, all = false) = true
end
class Table
  def initialize = @t = {}
  def []=(k, v)
    @t[k] = v
  end
  def to_h(&block) = block ? @t.to_h(&block) : @t.dup
  def swapped(&block) = @t.to_h(&block)
  def strings = @t.to_h { |k, v| [k.to_s, v] }
  def dig(name, *rest) = @t.dig(name.to_sym, *rest)
end
class Sub < Table
  def to_h = super { |k, v| [v, k] }
end
t = Table.new
t[:a] = 1
t[:b] = [2, 3]
p t.to_h, t.to_h { |k, v| [k.to_s, v] }, t.strings, t.dig("b", 1)
p t.swapped { |k, v| [v, k] }, t.swapped, t.swapped { |k| [k, 0] }
begin
  t.to_h { |k, v| k }
rescue TypeError => e
  puts e.message
end
s = Sub.new
s[:x] = 9
p s.to_h, s.strings, Ghost.new.anything
