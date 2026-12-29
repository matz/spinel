# An operator that only a builtin calls, whose body reads its operand as a Hash: Array#include? and its kin call an
# element's ==, inject its +, with whatever object is there
class Sym
  def ==(o)
    puts "== #{o.inspect}"
    o[:k].size == 1
  end
end
hash = { k: "a" }
p [Sym.new].include?(hash), [Sym.new].index(hash), [Sym.new].count(hash), [Sym.new].delete(hash).class
p [Sym.new].include?({ k: "ab" }), [Sym.new].include?({ "z" => 1, k: "b" })
begin
  [Sym.new].include?(3.5)
rescue NoMethodError
  puts "refused"
end

class Changes
  def ==(o)
    o[:k] << "?"
    true
  end
end
s = +"a"
p [Changes.new].include?({ k: s }), s

class Str
  def ==(o) = o["k"].size == 1
end
p [Str.new].include?({ "k" => "a" }), [Str.new].include?({ "k" => [1, 2] })

class Key
  def ==(o) = o.key?(:k)
end
p [Key.new].include?({ k: 1 }), [Key.new].include?({ 1 => 2 })

class Sum
  def initialize(n) = @n = n
  attr_reader :n
  def +(o) = Sum.new(@n + o[:k].size)
end
p [{ k: "a" }, { k: "bcd" }].inject(Sum.new(1), :+).n
