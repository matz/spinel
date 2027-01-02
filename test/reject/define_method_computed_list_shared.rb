# A loop over a computed list is refused where a method hands on the String the list made, which all its reads
# share, or where an earlier method may have changed an Array of the table through a slice
class Handed
  LIST = %i[x y].freeze
  LIST.map(&:to_s).each do |n|
    define_method("#{n}_value") { n }
  end
end
Handed.new.x_value << "!"
p Handed.new.x_value

class Sliced
  TABLE = { a: [[:early]] }
  def self.add = TABLE[:a][0..0][0] << :late
  add
  TABLE[:a].flatten.each { |n| define_method(n) { true } }
end
p Sliced.new.respond_to?(:late)
