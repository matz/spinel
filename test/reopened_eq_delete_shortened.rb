# spinel: gc-stress
# delete gives its argument where the == made the Array shorter and matched nothing; the block runs only where nothing was removed.
class Integer
  def ==(o)
    $act.call if $act
    "#{self}".eql?("#{o}")
  end
end
class Float
  def ==(o)
    $act.call if $act
    "#{self}".eql?("#{o}")
  end
end
class Symbol
  def ==(o)
    $act.call if $act
    equal?(o)
  end
end

def show(r)
  $act = nil
  p r, $a
end

$act = proc { $a.clear }
$a = [1, 2, 3]
show($a.delete(9))
$act = proc { $a.clear }
$a = [1, 2, 3]
show($a.delete("x"))
$act = proc { $a.clear }
$a = [1, 2, 3]
show($a.delete(2.5))
$act = proc { $a.clear }
$a = [1, 2, 3]
show($a.delete(nil))
$act = proc { $a.clear }
$a = [1, 2, 3]
show($a.delete(9) { |x| [:none, x] })
$a = [1, 2, 3]
show($a.delete(9) { |x| [:none, x] })
$act = proc { $f.clear }
$f = [1.5, 2.5]
r = $f.delete(9.5)
p r, $f
$f = [1.5, 2.5]
r = $f.delete([1])
p r, $f
$f = [1.5, 2.5]
r = $f.delete(3) { |x| [:none, x] }
p r, $f

def del(x, v) = x.delete(v)
def del_or(x, v) = x.delete(v) { |q| [:none, q] }
def arrays = [[1, 2, 3], [1.5, 2.5, 3.5], [:a, :b, :c], [1, "b", :c], { a: 1, b: 2, c: 3 }.keys]
acts = [proc { $a.clear }, proc { $a.pop }, proc { $a.shift }, proc { $a << $a[0] if $a.size.between?(1, 5) }, nil]
acts.each do |act|
  arrays.size.times do |j|
    [9, 2, 2.5, :b, :zz, "q", nil].each do |v|
      $a = arrays[j]
      $act = act
      show(del($a, v))
      $a = arrays[j]
      $act = act
      show(del_or($a, v))
    end
  end
end

# A frozen Array raises where the first element would move, and not on a miss.
$a = [1, 2, 3].freeze
p $a.delete(9)
begin
  $a.delete(1)
rescue => e
  p e.class
end
p $a
