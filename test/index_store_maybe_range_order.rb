# `@a[i] = v` where i may be a Range: @a is read before the block in the index runs, and the value runs once
class Swap
  attr_reader :first, :data, :log
  def initialize = (@data = ["a", "b", "c"]; @log = [])
  def swap(i) = (@log << :swap; @data = ["z", "y", "x"]; i)
  def put(i)
    @first = @data
    @data[[i].map { |k| swap(k) }.first] = "b"
    nil
  end
  def put_val(i)
    @first = @data
    @data[[i][0]] = [1].map { |k| swap(k); "n" }.first.to_s
    nil
  end
  def put_res(i)
    @first = @data
    r = (@data[[i].map { |k| swap(k) }.first] = begin
      swap(i)
      "r" + "s"
    rescue
      "e"
    end)
    p r
  end
end
[2, 0..1, -1, 1..].each do |i|
  %i[put put_val put_res].each do |m|
    w = Swap.new
    w.send(m, i)
    p [m, i, w.first, w.data, w.log]
  end
end
class Nums
  attr_reader :first, :data
  def initialize = @data = [1, 2, 3]
  def swap(i) = (@data = [9, 8, 7]; i)
  def put(i, v)
    @first = @data
    @data[[i].map { |k| swap(k) }.first] = [v].map { |q| swap(q) }.first
    nil
  end
end
[1, 0..1].each do |i|
  n = Nums.new
  n.put(i, 5)
  p n.first, n.data
end

# a value that can be nil keeps its nil
$n = 0
def nf(x) = ($n += 1; x > 1 ? nil : 0.5)
def ni(x) = ($n += 1; x > 1 ? nil : 7)
def go(a, i, v) = (a[[i].map { |k| k }.first] = v; a)
fs = [1.5, 2.5, 3.5]
is = [1, 2, 3]
ps = [1, "s", nil]
[0, 1..2].each do |ix|
  [1, 2].each do |x|
    a = fs.dup
    a[[ix][0]] = nf(x)
    p a
    b = is.dup
    r = (b[[ix][0]] = ni(x))
    p b, r
    d = ps.dup
    d[[ix][0]] = ni(x)
    p d
    e = ps.dup
    q = (e[[ix][0]] = nf(x))
    p e, q
  end
end
p $n
p go([1, 2], 0..0, 5), go([1.5], 0, 2.5)
