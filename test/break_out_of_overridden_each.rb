# A break out of an #each (reverse_each, each_pair, each_entry) that a subclass overrides: the call answers the method's
# own value where no break is taken. It was taken for the receiver, which did not compile where the method answers
# something else, and a boxed receiver answered itself.
class Base
  def each
    [1, 2].each { |x| yield x }
  end
  def reverse_each
    yield 2; yield 1
    :base
  end
end
class Kid < Base
  def each
    yield 5
    8
  end
  def reverse_each
    yield 6
    nil
  end
end
class Chained < Base
  def each
    super
    self
  end
end

def first_of(o)
  o.each { |x| p x; break }
  :after
end
p first_of(Base.new), first_of(Kid.new)

def times_ten(o, wanted) = o.each { |x| break x * 10 if x == wanted }
p times_ten(Base.new, 2), times_ten(Base.new, 3), times_ten(Kid.new, 5), times_ten(Kid.new, 6)
c = Chained.new
p times_ten(c, 1), times_ten(c, 9).equal?(c)

def back(o, wanted) = o.reverse_each { |x| break x + 100 if x == wanted }
p back(Base.new, 2), back(Base.new, 9), back(Kid.new, 6), back(Kid.new, 9)

# self's own
class Base
  def seek(wanted) = each { |x| break [x] if x == wanted }
  def seek_back(wanted) = self.reverse_each { |x| break [x] if x == wanted }
end
p Base.new.seek(2), Base.new.seek(7), Kid.new.seek(5), Kid.new.seek(7)
p Base.new.seek_back(1), Base.new.seek_back(7), Kid.new.seek_back(6), Kid.new.seek_back(7)

# a receiver known only at run time, an Array or a Hash among them
class Own
  def reverse_each = (yield 1; yield 2; :own)
  def each_pair = (yield :a, 1; 9)
  def each_entry = (yield 3; nil)
end
[[1, 2], Own.new, (1..2), Kid.new].each { |o| p o.reverse_each { |x| break x * 10 if x == 2 }, o.reverse_each { |x| break if x == 0 } }
[{ a: 1 }, Own.new].each { |o| p o.each_pair { |k, x| break k if x == 1 }, o.each_pair { |_, x| break if x == 0 } }
[[3, 2], Own.new].each { |o| p o.each_entry { |x| break -x if x == 3 }, o.each_entry { |x| break if x == 0 } }
