# A call or super into a method that can only raise has no value. As a puts or
# print argument, or a return through an ensure, it did not build.
class Base
  def w = super + 1
end

class K < Base
  def initialize(f = true) = @f = f

  def by_puts
    puts(w)
    7
  end

  def by_puts_list
    puts 1, w
    7
  end

  def by_print
    print(w)
    7
  end

  def by_ensure
    return w if @f
    7
  ensure
    @g = 1
  end

  def by_ensure_in_block
    [1].each do
      begin
        return w if @f
      ensure
        @g = 1
      end
    end
    7
  end
end

class Above
  def y = super + 1
end

class Below < Above
  def initialize(f = true) = @f = f

  def y
    puts(super)
    7
  end

  def kept
    return y_of_above if @f
    7
  ensure
    @g = 1
  end

  def y_of_above = 3
end

class Through < Above
  def initialize(f) = @f = f

  def y
    return super if @f
    7
  ensure
    @g = 1
  end
end

def read
  p yield
rescue NoMethodError => e
  p e.name
end

read { K.new.by_puts }
read { K.new.by_puts_list }
read { K.new.by_print }
read { K.new.by_ensure }
read { K.new(false).by_ensure }
read { K.new.by_ensure_in_block }
read { K.new(false).by_ensure_in_block }
read { Below.new.y }
read { Below.new.kept }
read { Through.new(true).y }
read { Through.new(false).y }
