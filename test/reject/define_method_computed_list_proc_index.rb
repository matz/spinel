# A loop over a computed list is refused where `X[n]` may hand the String the list made to a Proc
class Called
  MUTATE = ->(s) { s << "!" }
  LIST = %i[x].freeze
  LIST.map(&:to_s).each do |n|
    define_method("#{n}_size") { MUTATE[n]; n.size }
  end
end
p Called.new.x_size
