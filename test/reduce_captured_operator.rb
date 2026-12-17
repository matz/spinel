# Conversion can replace the captured operator. This fold keeps the
# converted Symbol, while the next fold reads the new value.
class Operator
  def to_str
    puts "convert"
    Fold.new.switch
    "+"
  end
end
class Fold
  op = Operator.new
  define_method(:switch) { op = :* }
  define_method(:run) { [2, 3].inject(10, op) }
end

fold = Fold.new
p fold.run
p fold.run
