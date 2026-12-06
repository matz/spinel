# A reopened Array's, Hash's or String's to_s or inspect calls super: the
# reopening replaced the builtin's own, so CRuby's is Kernel's, the
# default #<Name:0x...> text of the value.
class Array
  def to_s
    "A" + super
  end

  def inspect
    r = super
    "I" + r
  end
end

class Hash
  def to_s
    "H" + super()
  end
end

class String
  def inspect
    "S" + super
  end
end

def shape(t, head)
  t.start_with?(head) && t.end_with?(">") && t.size > head.size + 3
end

p shape([1].to_s, "A#<Array:0x")
p shape([].to_s, "A#<Array:0x")
p shape(["a", :b, 1.5].to_s, "A#<Array:0x")
p shape([1].inspect, "I#<Array:0x")
p shape("#{[2.5]}", "A#<Array:0x")
p shape({ a: 1 }.to_s, "H#<Hash:0x")
p shape({}.to_s, "H#<Hash:0x")
p shape("abc".inspect, "S#<String:0x")
puts "abc".to_s
x = [[1, 2], "s"][ARGV.size]
p shape(x.to_s, "A#<Array:0x")
a = [3]
p a.to_s == a.to_s
