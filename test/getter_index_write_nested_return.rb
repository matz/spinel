# An index write through a getter is evidence for every ivar the getter
# can hand back, a `return` nested in another return's value included:
# `return @a = begin return @b if @f; @a end` hands back @b when @f holds.
# Only the outer return's @a was counted, so `k.get[0] = "s"` wrote into an
# Integer Array of @b that dropped the String.
class K
  def initialize(f)
    @a = [1, 2]
    @b = [3, 4]
    @f = f
  end

  def get
    return @a = begin
      return @b if @f
      @a
    end
  end

  def show = p([@a, @b])
end

k = K.new(true)
k.get[0] = "s"
k.show
x = 0
k.instance_variable_get(:@b).each { |v| x += 1 if v.is_a?(String) }
p x
