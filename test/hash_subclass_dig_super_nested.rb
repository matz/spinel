# Hash#dig through super calls the dig of a nested subclass instance for
# the keys left, as CRuby's Hash#dig does.

class Ind < Hash
  def dig(*args)
    args[0] = args[0].to_s
    super(*args)
  end
end

inner = Ind.new
inner["views"] = 1234
outer = Ind.new
outer["this"] = inner
p outer.dig(:this, :views)
p outer.dig(:that, :views)

deep = Ind.new
deep["a"] = [10, Ind.new]
deep["a"][1]["b"] = {c: :found}
p deep.dig(:a, 1, :b, :c)

plain = {"x" => inner}
p plain.dig("x", :views)

class Counting < Hash
  def dig(key, *rest)
    $calls += 1
    super(key, *rest)
  end
end

$calls = 0
c = Counting.new
c[:a] = Counting.new
c[:a][:b] = Counting.new
c[:a][:b][:c] = 7
p c.dig(:a, :b, :c), $calls

class Rev < Array
  def dig(i, *rest)
    super(-1 - i, *rest)
  end
end

r = Rev.new
r << 1 << Rev.new.push(:x, :y)
p r.dig(0, 0)
