# Enumerable calls with a `&:name` block over the values of a Hash held in an ivar and stored into through its
# reader from outside the class (an Array of values known only late) run the block on each element.
class Book
  def initialize(n) = @n = n
  def parts = [@n, 2]
  def n = @n
  def big? = @n > 2
  def inspect = "B#{@n}"
end
class R
  def initialize = @all = {}
  def all = @all
end
r = R.new
r.all["a"] = Book.new(1)
r.all["b"] = Book.new(4)
v = r.all.values
p((v.filter_map(&:n) rescue $!.class))
p((v.min_by(&:n) rescue $!.class))
p((v.max_by(&:n) rescue $!.class))
p((v.sort_by(&:n) rescue $!.class))
p((v.partition(&:big?) rescue $!.class))
p((v.count(&:big?) rescue $!.class))
p((v.find(&:big?) rescue $!.class))
p((v.detect(&:big?) rescue $!.class))
p((v.find_index(&:big?) rescue $!.class))
p((v.any?(&:big?) rescue $!.class))
p((v.all?(&:big?) rescue $!.class))
p((v.none?(&:big?) rescue $!.class))
p((v.one?(&:big?) rescue $!.class))
p((v.reject(&:big?) rescue $!.class))
p((v.select(&:big?) rescue $!.class))
p((v.sum(&:n) rescue $!.class))
p((v.uniq(&:n) rescue $!.class))
p((v.each_with_index(&:n).size rescue $!.class))
p((v.minmax_by(&:n) rescue $!.class))
p((v.take_while(&:big?) rescue $!.class))
p((v.drop_while(&:big?) rescue $!.class))
p((v.tally(&:n) rescue $!.class))
p((v.group_by(&:n) rescue $!.class))
p((v.each_entry(&:n).size rescue $!.class))
p v.flat_map(&:parts), v.collect_concat(&:parts)
