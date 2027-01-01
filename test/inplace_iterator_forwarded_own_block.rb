# The method's own block handed on to an iterator that changes its Array in place, from a method of the same name, called
# with and without a block, over one Array type and over two.
class B1
  def initialize(a) = @a = a
  def a = @a
  def select!(&b) = @a.select!(&b)
  def go(&) = @a.select!(&)
  def chain(&b)
    @a.select!(&b)
    self
  end
end
n = B1.new([3, 1, 2])
p n.select! { |x| x > 1 }
p n.a, n.select!.with_index { |x, i| i > 0 }, n.a
k = B1.new([3, 1, 2])
p k.go.class, k.go { |x| x > 1 }
class B2
  def initialize(a) = @a = a
  def a = @a
  def select!(&b) = @a.select!(&b)
  def go(&) = @a.select!(&)
  def chain(&b)
    @a.select!(&b)
    self
  end
end
n = B2.new([3, 1, 2])
p n.select! { |x| x > 1 }
p n.a, n.select!.with_index { |x, i| i > 0 }, n.a
w = B2.new(["a", "b"])
p w.select! { |x| x }, w.a
k = B2.new([3, 1, 2])
p k.go.class, k.go { |x| x > 1 }
class B3
  def initialize(a) = @a = a
  def a = @a
  def reject!(&b) = @a.reject!(&b)
  def go(&) = @a.reject!(&)
  def chain(&b)
    @a.reject!(&b)
    self
  end
end
n = B3.new([3, 1, 2])
p n.reject! { |x| x > 2 }
p n.a, n.reject!.with_index { |x, i| i > 0 }, n.a
k = B3.new([3, 1, 2])
p k.go.class, k.go { |x| x > 2 }
class B4
  def initialize(a) = @a = a
  def a = @a
  def reject!(&b) = @a.reject!(&b)
  def go(&) = @a.reject!(&)
  def chain(&b)
    @a.reject!(&b)
    self
  end
end
n = B4.new([3, 1, 2])
p n.reject! { |x| x > 2 }
p n.a, n.reject!.with_index { |x, i| i > 0 }, n.a
w = B4.new(["a", "b"])
p w.reject! { |x| x }, w.a
k = B4.new([3, 1, 2])
p k.go.class, k.go { |x| x > 2 }
class B5
  def initialize(a) = @a = a
  def a = @a
  def keep_if(&b) = @a.keep_if(&b)
  def go(&) = @a.keep_if(&)
  def chain(&b)
    @a.keep_if(&b)
    self
  end
end
n = B5.new([3, 1, 2])
p n.keep_if { |x| x > 1 }
p n.a, n.keep_if.each { |x| x > 2 }, n.a
w = B5.new(["a", "b"])
p w.keep_if { |x| x }, w.a
k = B5.new([3, 1, 2])
p k.go.class, k.go { |x| x > 1 }
class B6
  def initialize(a) = @a = a
  def a = @a
  def delete_if(&b) = @a.delete_if(&b)
  def go(&) = @a.delete_if(&)
  def chain(&b)
    @a.delete_if(&b)
    self
  end
end
n = B6.new([3, 1, 2])
p n.delete_if { |x| x > 2 }
p n.a, n.delete_if.with_index { |x, i| i > 0 }, n.a
w = B6.new(["a", "b"])
p w.delete_if { |x| x }, w.a
k = B6.new([3, 1, 2])
p k.go.class, k.go { |x| x > 2 }
class B7
  def initialize(a) = @a = a
  def a = @a
  def sort_by!(&b) = @a.sort_by!(&b)
  def go(&) = @a.sort_by!(&)
  def chain(&b)
    @a.sort_by!(&b)
    self
  end
end
n = B7.new([3, 1, 2])
p n.sort_by! { |x| -x }
p n.a, n.sort_by!.with_index { |x, i| i }, n.a
k = B7.new([3, 1, 2])
p k.go.class, k.go { |x| -x }
class B8
  def initialize(a) = @a = a
  def a = @a
  def sort_by!(&b) = @a.sort_by!(&b)
  def go(&) = @a.sort_by!(&)
  def chain(&b)
    @a.sort_by!(&b)
    self
  end
end
n = B8.new([3, 1, 2])
p n.sort_by! { |x| -x }
p n.a, n.sort_by!.with_index { |x, i| i }, n.a
w = B8.new(["a", "b"])
p w.sort_by! { |x| x }, w.a
k = B8.new([3, 1, 2])
p k.go.class, k.go { |x| -x }
class B9
  def initialize(a) = @a = a
  def map!(&b) = @a.map!(&b)
end
n = B9.new([3, 1, 2])
m = B9.new(["a"])
p n.map! { |x| x + 1 }, m.map!(&:upcase)
class B10
  def initialize(a) = @a = a
  def map!(*a, &b) = @a.map!(*a, &b)
end
n = B10.new([3, 1, 2])
m = B10.new(["a"])
p n.map! { |x| x + 1 }, m.map!(&:upcase)
class B11
  def initialize(a) = @a = a
  def map!(&b) = @a.__send__(:map!, &b)
end
n = B11.new([3, 1, 2])
m = B11.new(["a"])
p n.map! { |x| x + 1 }, m.map!(&:upcase)
class B12
  def initialize(a) = @a = a
  def select!(*a, &b) = @a.__send__(:select!, *a, &b)
end
n = B12.new([3, 1, 2])
m = B12.new(["a"])
p((n.select!{ |x| x == x }), (m.select!{ |x| x == x }))
class B13
  def initialize(a) = @a = a
  def reject!(*a, &b) = @a.__send__(:reject!, *a, &b)
end
n = B13.new([3, 1, 2])
m = B13.new(["a"])
p((n.reject!{ |x| x != x }), (m.reject!{ |x| x != x }))
class B14
  def initialize(a) = @a = a
  def delete_if(*a, &b) = @a.__send__(:delete_if, *a, &b)
end
n = B14.new([3, 1, 2])
m = B14.new(["a"])
p((n.delete_if{ |x| x != x }), (m.delete_if{ |x| x != x }))
class B15
  def initialize(a) = @a = a
  def map!(&b)
    @a.map!(&b)
    self
  end
  def a = @a
end
n = B15.new([3, 1, 2])
m = B15.new(["a"])
n.map! { |x| x + 1 }
m.map!(&:upcase)
p n.a, m.a
class B16
  def initialize(a) = @a = a
  def delete_if = @a.delete_if
end
n = B16.new([3, 1, 2])
m = B16.new(["a"])
p n.delete_if.class, m.delete_if.size
