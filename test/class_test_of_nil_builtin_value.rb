# A class test of a variable that can be nil reads the nil: `x.is_a?(Array)`,
# `Array === x`, case/when and case/in answer as NilClass does before the
# variable is set, for a value of each builtin class.

class Held
  def self.set = @list = [1, 2]
  def self.test = [@list.is_a?(Array) ? :array : :other, Array === @list, @list.is_a?(NilClass)]

  def set
    @hash = { a: 1 }
    @block = proc { 1 }
  end

  def test
    kind = case @block
           when Proc then :proc
           else :other
           end
    [@hash.kind_of?(Hash) ? :hash : :other, @hash.instance_of?(Hash) ? 1 : 0, @block.is_a?(Proc), Proc === @block, kind]
  end
end

p Held.test
Held.set
p Held.test

held = Held.new
p held.test
held.set
p held.test

def array(set)
  x = [1] if set
  if x.is_a?(Array) then "#{x.size} element" else "no Array: #{x.inspect}" end
end
p array(false), array(true)

def objects(set)
  x = [Held.new] if set
  [x.is_a?(Array), x.is_a?(NilClass), x.is_a?(Object), (x.kind_of?(Array) ? 1 : 0)]
end
p objects(false), objects(true)

def strings(x = nil)
  return :none unless x.is_a?(Array)
  x.join("-")
end
p strings, strings(["a", "b"])

def symbol(set)
  x = :s if set
  w = case x
      when Symbol then :when
      else :else
      end
  i = case x
      in Symbol then :in
      else :else
      end
  [x.is_a?(Symbol), Symbol === x, x.is_a?(NilClass), x.is_a?(Comparable), w, i, (x in NilClass)]
end
p symbol(false), symbol(true)

def klass(set)
  x = String if set
  w = case x
      when Class then :class
      when nil then :nil
      end
  [x.is_a?(NilClass) ? 1 : 0, NilClass === x, Class === x, w, (x in Module)]
end
p klass(false), klass(true)

def time(set)
  x = Time.at(0) if set
  w = case x
      when Time then :time
      else :else
      end
  [x.is_a?(Time), Time === x, x.is_a?(NilClass), w, (x in Time)]
end
p time(false), time(true)

def big(set)
  x = 2**80 if set
  w = case x
      when Integer then :integer
      else :else
      end
  [x.is_a?(Integer), Integer === x, x.is_a?(NilClass), w]
end
p big(false), big(true)

def queue(set)
  x = Queue.new if set
  [x.is_a?(Queue), x.instance_of?(Queue), x.is_a?(NilClass), Queue === x]
end
p queue(false), queue(true)

def io(set)
  x = $stdout if set
  [x.is_a?(IO) ? 1 : 0, IO === x, x.is_a?(Object), x.is_a?(Kernel), NilClass === x]
end
p io(false), io(true)

Row = Struct.new(:regexp, :match, :lines)
def row(r)
  w = case r.match
      when MatchData then :match
      else :else
      end
  [r.regexp.is_a?(Regexp), w, r.lines.is_a?(Enumerator) ? 1 : 0]
end
p row(Row.new), row(Row.new(/a/, "a".match(/a/), [1].each))

# a value that is never nil keeps its answer
def never(x) = x.is_a?(Array) ? x.sum : 0
p never([1, 2, 3])
