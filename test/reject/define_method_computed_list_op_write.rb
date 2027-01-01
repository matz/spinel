# A loop over a computed list is refused where a method hands on the String the list made and `<<=` may change it
class Handed
  LIST = %i[x].freeze
  LIST.map(&:to_s).each do |n|
    define_method("#{n}_value") { n }
  end
end
v = Handed.new.x_value
v <<= "!"
p Handed.new.x_value
