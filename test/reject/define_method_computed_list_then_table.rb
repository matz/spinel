# A loop over a constant's Array is refused where a loop over a computed list before it changes that Array
class Changed
  NAMES = [:early]
  LIST = [:x].freeze
  LIST.reverse.each do |n|
    define_method(n) { true }
    NAMES[0] = :late
  end
  NAMES.each { |n| define_method(n) { true } }
end
p Changed.new.respond_to?(:late), Changed.new.respond_to?(:early)
