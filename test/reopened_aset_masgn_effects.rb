# A reopened Hash#[]= as a multiple-assignment target runs user code: the
# right side is read before the writer changes it, and a short right side
# gives nil to the last target.
class Hash
  def []=(k, v)
    $values[1] = 99 if $values
    store(k, v)
  end
end
$values = [10, 20]
h = {}
h[:a], x = $values
p h, x

$values = nil
h = {}
w = [h, "s"][ARGV.size]
values = [1]
w[:a], w[:b] = values
p h
f = {}
f[:x], f[:y] = [1.5]
p f
