# A method of Enumerable a class makes private or protected: refused through a splat and without one, where another
# class defines the method with a rest parameter, and by public_send; __send__ takes no notice.
class Bag
  def first(*r) = [:bag, r]
  def sum(*r) = [:bag, r]
end
class Priv
  include Enumerable
  def each
    yield 5
  end
  private :first, :sum
end
class SubPriv < Priv; end
class Opened < Priv
  public :first, :sum
end
class Prot
  include Enumerable
  def each
    yield 6
  end
  protected :first, :sum
end
class SubProt < Prot
  def ask(o, *a) = o.first(*a)
end
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
def go_first(t, *a) = t.first(*a)
def go_sum(t, *a) = t.sum(*a)
def named(t, n, *a) = t.public_send(n, *a)
def blind(t, *a) = t.__send__(:first, *a)
[Bag.new, [1, 2], Priv.new, SubPriv.new, Opened.new, Prot.new, SubProt.new].each do |t|
  try { go_first(t, 1) }
  try { go_first(t) }
  try { go_sum(t, 10) }
  try { blind(t, 1) }
  try { t.first(1) }
  try { t.public_send(:first, 1) }
  try { t.public_send(:sum) }
  try { named(t, :first, 1) }
  try { t.__send__(:first, 1) }
  try { t.sum }
end
[Prot.new, SubProt.new, [7]].each { |t| try { SubProt.new.ask(t, 1) } }
try { Prot.new.public_send(:first, 1) }
