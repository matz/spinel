# A loop over a computed list is refused where a search ahead of it gives an Array of the table to the program's own `==`
class Mutator
  def to_ary = nil
  def ==(other)
    other << :late
    false
  end
end
class Searched
  TABLE = [[:early]]
  TABLE.include?(Mutator.new)
  TABLE.flatten.each { |n| define_method(n) { true } }
end
p Searched.new.respond_to?(:late)
