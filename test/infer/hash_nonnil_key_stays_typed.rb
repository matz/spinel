# A key that is never nil where it is stored, cleared by a guard or given a
# value by `||`, here or in the method that answers it, or left to its default
# by a nil that binds the parameter after it, keeps the Hash typed.
def pick(f) = f ? 1 : nil
def key(f) = pick(f) || 8
class Counts
  def initialize; @h = {1 => 1}; end
  def guarded(f)
    k = pick(f)
    return 0 unless k
    @h[k] = 2
  end
  def here(f) = @h[pick(f) || 7] = 3
  def there(f) = @h[key(f)] = 4
  def opt(k = 5, v) = @h[k] = v.inspect.size
  def size = @h.size
end
c = Counts.new
c.guarded(true); c.here(false); c.there(false); c.opt(nil)
p c.size
