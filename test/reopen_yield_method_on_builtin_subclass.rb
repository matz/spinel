# A yielding method of a reopened Array, Hash or String called on an
# instance of the program's subclass of that builtin, with a block and
# without one: blockless, it returns its to_enum Enumerator or its value,
# also through public_send (activesupport's Array#extract! on an
# ArrayInquirer).
class Hash
  def each_key_twice
    return to_enum(:each_key_twice) unless block_given?
    each_key { |k| yield k; yield k }
    self
  end
end
class Opts < Hash
end
o = Opts.new
o[:a] = 1
p o.each_key_twice.to_a
o.each_key_twice { |k| p k }
class String
  def each_twice
    return 0 unless block_given?
    yield self; yield self
    2
  end
end
class Name < String
end
n = Name.new("x")
p n.each_twice
p n.each_twice { |s| p s }
class Array
  def pairs
    return to_enum(:pairs) unless block_given?
    each_slice(2) { |a, b| yield a, b }
  end
end
class Inq < Array
end
q = Inq.new([1, 2, 3, 4])
p q.pairs.to_a
q.pairs { |a, b| p a + b }
p %i[pairs size].map { |m| q.public_send(m).class }
class Array
  def extract_all
    return to_enum(:extract_all) unless block_given?
    []
  end
end
p %i[empty? size].map { |m| Inq.new([1]).public_send(m) }
p Inq.new([1]).extract_all.class
