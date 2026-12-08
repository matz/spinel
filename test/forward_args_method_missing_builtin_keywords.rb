class H
  def method_missing(name, ...)
    name == :foo ? "abcd".byteslice(...) : super
  end
end
class Other
  def method_missing(name, *a) = a
end
h = H.new
p h.method_missing(:foo, 1)
p h.foo(1)
p h.foo(1, 2), h.foo(0, **{})
begin
  h.foo(1, key: 2)
rescue TypeError
  p :bad_length
end
begin
  h.unknown(1, 2, key: 3)
rescue NoMethodError => e
  p e.args
end

class Fetcher
  def method_missing(name, ...)
    name == :entry ? [7].fetch(...) : super
  end
end

fetcher = Fetcher.new
p fetcher.method_missing(:entry, 0)
p fetcher.entry(1, 8)
p fetcher.entry(2) { |index| index + 10 }

class Lines
  def method_missing(name, ...)
    name == :parts ? "ab\ncd\n".lines(...) : super
  end
end

lines = Lines.new
p lines.method_missing(:parts, "\n")
p lines.parts(chomp: true)

class Mixed
  def method_missing(name, ...)
    return "abc\ndef".lines(...) if name == :parts
    name == :slice ? "abcd".byteslice(...) : super
  end
end

mixed = Mixed.new
p mixed.method_missing(:slice, 1), mixed.slice(1)
p mixed.parts("\n"), mixed.parts(chomp: true)
begin
  mixed.unknown(1, 2, key: 3)
rescue NoMethodError => e
  p e.args
end

class Ordered
  def receiver
    puts "receiver"
    [7]
  end

  def method_missing(name, ...)
    name == :entry ? receiver.fetch(...) : super
  end
end

def operand(label, value)
  puts label
  value
end

ordered = Ordered.new
p ordered.method_missing(:entry, 0)
p (puts "caller"; ordered).entry(operand("position", 2), **operand("keywords", {})) {
  |index| operand("block", index + 10)
}
begin
  ordered.unknown(operand("missing position", 3), **operand("missing keywords", { k: 4 })) {
    raise "unexpected yield"
  }
rescue NoMethodError => e
  p e.args
end
begin
  mixed.slice(1, 2, key: 3)
rescue ArgumentError => e
  puts e.message
end
begin
  mixed.slice(key: 3)
rescue TypeError => e
  puts e.message
end

class Prefixed
  def initialize
    @text = "abcd"
  end

  def prefix
    puts "prefix"
    @text = "wxyz"
    0
  end

  def method_missing(name, ...)
    name == :slice ? @text.byteslice(prefix, ...) : super
  end
end

prefixed = Prefixed.new
p prefixed.method_missing(:slice, 1), prefixed.slice(2)
begin
  prefixed.slice(1, 2)
rescue ArgumentError => e
  puts e.message
end

class Picks
  def method_missing(name, ...)
    return [3, 4, 5].values_at(0, 2, ...) if name == :prefixed
    return [].push(...) if name == :collect
    name == :indices ? [3, 4, 5].values_at(...) : super
  end
end

picks = Picks.new
p picks.method_missing(:indices, 1), picks.indices(1), picks.prefixed(1)
p picks.indices(**{}), picks.collect(1, k: 2), picks.collect({}, **{})
begin
  picks.indices(k: 2)
rescue TypeError => e
  puts e.message
end

class Selection
  def initialize(use_array)
    @use_array = use_array
  end

  def target
    puts "selection receiver"
    @use_array ? [4, 5] : { 0 => 6, 1 => 7 }
  end

  def prefix
    puts "selection prefix"
    1
  end

  def method_missing(name, ...)
    name == :pick ? target.values_at(prefix, ...) : super
  end
end

array = Selection.new(true)
hash = Selection.new(false)
p array.method_missing(:pick, 0), array.pick(0), hash.pick(0)
