# A boxed value whose class has no comparison of its own (true, false,
# nil, an Array's `<`, a Hash's `<=>`, a Range, an Object) finds the
# program's Object method, as CRuby's lookup does. One that Object does not
# define stays a NoMethodError; a String or an Integer keeps its own.
class Object
  def >(o) = "obj-gt"
  def <=(o) = "obj-le"
  def <=>(o) = 7
end
class Money
  def initialize(v) = @v = v
  def <(o) = "money-lt"
end
xs = [true, false, nil, [1], {a: 1}, 1..2, Object.new, Money.new(1), 3, 1.5, "s", :s]
xs.each do |x|
  row = [">", "<", "<=", ">=", "<=>"].map do |op|
    x.public_send(:itself).then { |v| begin; case op
      when ">" then v > 0
      when "<" then v < 0
      when "<=" then v <= 0
      when ">=" then v >= 0
      else v <=> 0
      end; rescue => e; e.class; end }
  end
  p [x.class, row] unless x.is_a?(Money)
  p [x.class, row[0], row[1], row[2]] if x.is_a?(Money)
end
